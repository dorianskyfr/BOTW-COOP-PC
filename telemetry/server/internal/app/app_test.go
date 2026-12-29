package app

import (
	"archive/zip"
	"bytes"
	"compress/gzip"
	"context"
	"crypto/sha256"
	"encoding/hex"
	"encoding/json"
	"fmt"
	"io"
	"net/http"
	"net/http/httptest"
	"net/netip"
	"net/url"
	"os"
	"path/filepath"
	"regexp"
	"strings"
	"sync"
	"testing"
	"time"

	"golang.org/x/crypto/bcrypt"

	"diagd/internal/synth"
)

const password = "synthetic-test-password"

func newApp(t *testing.T, change func(*Config)) *App {
	t.Helper()
	c := Default()
	c.DataDir = t.TempDir()
	h, _ := bcrypt.GenerateFromPassword([]byte(password), bcrypt.MinCost)
	c.PasswordHash = string(h)
	c.RateIP, c.RatePlayer = 100000, 100000
	if change != nil {
		change(&c)
	}
	a, err := New(c)
	if err != nil {
		t.Fatal(err)
	}
	t.Cleanup(func() { a.Close() })
	return a
}

func serve(a *App, r *http.Request) *httptest.ResponseRecorder {
	if r.RemoteAddr == "" {
		r.RemoteAddr = "192.0.2.1:1000"
	}
	w := httptest.NewRecorder()
	a.Handler().ServeHTTP(w, r)
	return w
}

func send(t *testing.T, a *App, r synth.Run, part string, lines []string) int {
	t.Helper()
	req, err := synth.Request("http://x", r, part, lines, a.cfg.IngestKey)
	if err != nil {
		t.Fatal(err)
	}
	return serve(a, req).Code
}

func story(t *testing.T, a *App, players int, seed string) []synth.Run {
	t.Helper()
	runs := synth.Story(players, time.Now().Add(-time.Hour).UnixMilli(), seed)
	for _, r := range runs {
		for _, part := range r.Names() {
			if code := send(t, a, r, part, r.Parts()[part]); code != 201 {
				t.Fatalf("upload %s: %d", part, code)
			}
		}
	}
	a.IndexPending(context.Background())
	return runs
}

func count(t *testing.T, a *App, q string, args ...any) (n int) {
	t.Helper()
	if err := a.db.QueryRow(q, args...).Scan(&n); err != nil {
		t.Fatal(err)
	}
	return n
}

func files(a *App, sub string) int {
	l, _ := filepath.Glob(filepath.Join(a.cfg.DataDir, sub))
	return len(l)
}

func TestIdempotentAndFinalFlag(t *testing.T) {
	a := newApp(t, nil)
	r := synth.Story(2, 1_800_000_000_000, "a")[0]
	r.Final = false
	if c := send(t, a, r, "events", r.Lines); c != 201 {
		t.Fatal(c)
	}
	if c := send(t, a, r, "events", r.Lines); c != 200 {
		t.Fatal(c)
	}
	if n := count(t, a, `SELECT final FROM runs`); n != 0 {
		t.Fatal("final too early")
	}
	r.Final = true // same bytes, the game has closed since
	if c := send(t, a, r, "events", r.Lines); c != 200 {
		t.Fatal(c)
	}
	if count(t, a, `SELECT final FROM runs`) != 1 || count(t, a, `SELECT count(*) FROM parts`) != 1 || files(a, "files/*/*") != 1 {
		t.Fatal("state after resend")
	}
}

func TestLongerReplacesShorterDoesNot(t *testing.T) {
	a := newApp(t, nil)
	r := synth.Story(2, 1_800_000_000_000, "b")[0]
	short, long := r.Lines[:10], r.Lines[:30]
	for i, c := range []struct {
		lines []string
		code  int
		kept  int
	}{{short, 201, 9}, {long, 201, 29}, {short, 200, 29}, {r.Lines[:5], 200, 29}} {
		if got := send(t, a, r, "events", c.lines); got != c.code {
			t.Fatalf("step %d: %d", i, got)
		}
		a.IndexPending(context.Background())
		if n := count(t, a, `SELECT count(*) FROM events`); n != c.kept {
			t.Fatalf("step %d: %d events", i, n)
		}
		if files(a, "files/*/*") != 1 || files(a, "tmp/*") != 0 {
			t.Fatalf("step %d: leftover files", i)
		}
	}
	other := r
	other.Player = synth.ID("someone", 16)
	lines := append([]string{strings.Replace(r.Lines[0], r.Player, other.Player, 1)}, r.Lines[1:]...)
	if c := send(t, a, other, "events", lines); c != 400 {
		t.Fatal("another player took the run: ", c)
	}
}

func TestConcurrentIdentical(t *testing.T) {
	a := newApp(t, nil)
	r := synth.Story(2, 1_800_000_000_000, "c")[0]
	codes := make(chan int, 16)
	var wg sync.WaitGroup
	for range 16 {
		wg.Add(1)
		go func() {
			defer wg.Done()
			codes <- send(t, a, r, "events", r.Lines)
		}()
	}
	wg.Wait()
	close(codes)
	got := map[int]int{}
	for c := range codes {
		got[c]++
	}
	if got[201] != 1 || got[200] != 15 || files(a, "files/*/*") != 1 || files(a, "tmp/*") != 0 {
		t.Fatal(got)
	}
}

func post(a *App, path, player string, body []byte, sha string) int {
	req := httptest.NewRequest("POST", path, bytes.NewReader(body))
	if sha == "" {
		h := sha256.Sum256(body)
		sha = hex.EncodeToString(h[:])
	}
	req.Header.Set("X-Report-Sha256", sha)
	req.Header.Set("X-Report-Player", player)
	req.Header.Set("X-Report-Final", "1")
	return serve(a, req).Code
}

func TestRejects(t *testing.T) {
	a := newApp(t, func(c *Config) { c.MaxUnpacked, c.MaxBody = 1<<20, 64<<10 })
	r := synth.Story(2, 1_800_000_000_000, "d")[0]
	good, _ := synth.Body(r.Lines[:5])
	path := "/v1/reports/" + r.Run + "/events"
	var bomb bytes.Buffer
	zw := gzip.NewWriter(&bomb)
	io.WriteString(zw, r.Lines[0]+"\n")
	for range 2000 {
		zw.Write(bytes.Repeat([]byte("a\n"), 1000))
	}
	zw.Close()
	if c := post(a, path, r.Player, bomb.Bytes(), ""); c != 413 {
		t.Fatal("zip bomb: ", c)
	}
	one, _ := synth.Body([]string{r.Lines[0], strings.Repeat("x", 4<<20)}) // one endless line
	if c := post(a, path, r.Player, one, ""); c != 413 {
		t.Fatal("endless line: ", c)
	}
	if c := post(a, path, r.Player, make([]byte, 100<<10), ""); c != 413 {
		t.Fatal("big body: ", c)
	}
	other, _ := synth.Body([]string{`{"k":"head","v":1,"run":"` + synth.ID("z", 32) + `","player":"` + r.Player + `"}`})
	for name, c := range map[string]int{
		"not gzip":   post(a, path, r.Player, []byte("hello"), ""),
		"truncated":  post(a, path, r.Player, good[:len(good)-6], ""),
		"sha":        post(a, path, r.Player, good, strings.Repeat("0", 64)),
		"player":     post(a, path, "BOB", good, ""),
		"head":       post(a, path, synth.ID("p", 16), good, ""),
		"head run":   post(a, path, r.Player, other, ""),
		"part":       post(a, "/v1/reports/"+r.Run+"/saves", r.Player, good, ""),
		"run short":  post(a, "/v1/reports/abc/events", r.Player, good, ""),
		"run upper":  post(a, "/v1/reports/"+strings.ToUpper(r.Run)+"/events", r.Player, good, ""),
		"traversal":  post(a, "/v1/reports/..%2F..%2Fetc/events", r.Player, good, ""),
		"backslash":  post(a, "/v1/reports/..%5C..%5Cx/events", r.Player, good, ""),
		"empty gzip": post(a, path, r.Player, func() []byte { b, _ := synth.Body(nil); return b }(), ""),
	} {
		if c != 400 {
			t.Errorf("%s: %d", name, c)
		}
	}
	if files(a, "files/*/*") != 0 || files(a, "tmp/*") != 0 || count(t, a, `SELECT count(*) FROM runs`) != 0 {
		t.Fatal("something was stored")
	}
}

func TestKeyHealthDelete(t *testing.T) {
	a := newApp(t, func(c *Config) { c.IngestKey = "synthetic-ingest-key" })
	w := serve(a, httptest.NewRequest("GET", "/v1/health", nil))
	if w.Code != 200 || !strings.Contains(w.Body.String(), `"retention_days":30`) {
		t.Fatal(w.Code, w.Body)
	}
	r := synth.Story(2, 1_800_000_000_000, "e")[0]
	req, _ := synth.Request("http://x", r, "events", r.Lines, "wrong")
	if c := serve(a, req).Code; c != 401 {
		t.Fatal(c)
	}
	if c := send(t, a, r, "events", r.Lines); c != 201 {
		t.Fatal(c)
	}
	a.IndexPending(context.Background())
	del := func(run, value string) int {
		req := httptest.NewRequest("DELETE", "/v1/reports/"+run, nil)
		req.Header.Set("X-Report-Delete", value)
		return serve(a, req).Code
	}
	if c := del(r.Run, synth.ID("nope", 64)); c != 401 {
		t.Fatal(c)
	}
	if c := del(r.Run, "short"); c != 400 {
		t.Fatal(c)
	}
	if c := del(r.Run, synth.DeleteValue(r.Run)); c != 204 {
		t.Fatal(c)
	}
	if c := del(r.Run, synth.DeleteValue(r.Run)); c != 404 {
		t.Fatal(c)
	}
	for _, tb := range []string{"runs", "parts", "events", "members", "findings"} {
		if n := count(t, a, `SELECT count(*) FROM `+tb); n != 0 {
			t.Error(tb, n)
		}
	}
	if files(a, "files/*") != 0 {
		t.Fatal("files remain")
	}
}

func TestGroupingSkewAndFindings(t *testing.T) {
	a := newApp(t, nil)
	runs := story(t, a, 3, "f")
	s := synth.ID("sessionf", 16)
	if n := count(t, a, `SELECT count(DISTINCT run) FROM members WHERE s=?`, s); n != 2 {
		t.Fatal("members ", n)
	}
	if off := count(t, a, `SELECT off FROM members WHERE run=?`, runs[1].Run); off != -41900 {
		t.Fatal("guest offset ", off)
	}
	if count(t, a, `SELECT holes FROM runs WHERE run=?`, runs[0].Run) != 3 {
		t.Fatal("holes")
	}
	if n := count(t, a, `SELECT count(*) FROM runs r WHERE `+crashSQL); n != 1 {
		t.Fatal("crashes ", n)
	}
	for _, typ := range []string{"authority", "reward_twice", "reward_lost", "item_twice", "desync"} {
		if n := count(t, a, `SELECT count(*) FROM findings WHERE s=? AND type=?`, s, typ); n != 1 {
			t.Error(typ, n)
		}
	}
	sc := scope{s, "s"}
	members, err := a.membersOf(sc)
	if err != nil {
		t.Fatal(err)
	}
	named, unnamed, err := a.missing(sc, members)
	if err != nil || len(named) != 1 || named[0] != synth.ID("playerfthird", 16) || unnamed != 0 {
		t.Fatal(named, unnamed, err)
	}
	// On the common clock the guest's join sits next to the host seeing it.
	lines, err := a.timeline(sc, filter{limit: 10}, members)
	if err != nil {
		t.Fatal(err)
	}
	for i := 1; i < len(lines); i++ {
		if lines[i].Ts < lines[i-1].Ts {
			t.Fatal("order")
		}
	}
	if got := lines[1].K + lines[2].K; got != "player.joinsession.join" && got != "session.joinplayer.join" || lines[2].Ts != lines[1].Ts {
		t.Fatal(got, lines[1].Ts, lines[2].Ts)
	}
}

func TestAuthorityHandoverIsNotAConflict(t *testing.T) {
	ev := func(run string, ts int64, to float64) row {
		return row{run: run, ts: ts, k: "authority", e: event{"obj": "1", "name": "x", "to": to}}
	}
	evs := []row{ev("a", 1000, 1), ev("b", 1100, 1), ev("a", 20000, 0), ev("b", 20200, 0)}
	if f := findings(evs, map[string]int64{"a": 90000, "b": 90000}); len(f) != 0 {
		t.Fatal(f)
	}
}

func TestPurge(t *testing.T) {
	a := newApp(t, nil)
	story(t, a, 2, "g")
	if err := a.Purge(); err != nil || count(t, a, `SELECT count(*) FROM runs`) != 2 {
		t.Fatal("purged too early", err)
	}
	a.now = func() time.Time { return time.Now().Add(31 * 24 * time.Hour) }
	if err := a.Purge(); err != nil {
		t.Fatal(err)
	}
	for _, tb := range []string{"runs", "parts", "events", "members", "findings"} {
		if n := count(t, a, `SELECT count(*) FROM `+tb); n != 0 {
			t.Error(tb, n)
		}
	}
	if files(a, "files/*") != 0 {
		t.Fatal("files remain")
	}
	if count(t, a, `PRAGMA auto_vacuum`) != 2 {
		t.Fatal("auto_vacuum not applied")
	}
}

func TestDiskLimit(t *testing.T) {
	a := newApp(t, nil)
	runs := story(t, a, 2, "h")
	a.db.Exec(`UPDATE runs SET updated=1000 WHERE run=?`, runs[0].Run)
	a.db.Exec(`UPDATE runs SET updated=? WHERE run=?`, time.Now().UnixMilli(), runs[1].Run)
	a.cfg.MaxDisk = a.usage() - 1
	if err := a.Purge(); err != nil {
		t.Fatal(err)
	}
	if count(t, a, `SELECT count(*) FROM runs WHERE run=?`, runs[0].Run) != 0 {
		t.Fatal("oldest kept")
	}
	if a.usage() > a.cfg.MaxDisk && count(t, a, `SELECT count(*) FROM runs`) != 0 {
		t.Fatal("still over the limit")
	}
}

func TestRateLimits(t *testing.T) {
	for name, change := range map[string]func(*Config){
		"ip":     func(c *Config) { c.RateIP = 4 },
		"player": func(c *Config) { c.RatePlayer = 4 },
	} {
		a := newApp(t, change)
		r := synth.Story(2, 1_800_000_000_000, "i")[0]
		var codes []int
		for range 3 {
			codes = append(codes, send(t, a, r, "events", r.Lines))
		}
		if fmt.Sprint(codes) != "[201 200 429]" {
			t.Fatal(name, codes)
		}
		req, _ := synth.Request("http://x", r, "events", r.Lines, "")
		if serve(a, req).Header().Get("Retry-After") == "" {
			t.Fatal(name, "no Retry-After")
		}
		a.now = func() time.Time { return time.Now().Add(time.Minute) }
		if c := send(t, a, r, "events", r.Lines); c != 200 {
			t.Fatal(name, "not refilled", c)
		}
	}
}

func TestClientIP(t *testing.T) {
	a := newApp(t, func(c *Config) { c.TrustedProxy = []netip.Prefix{netip.MustParsePrefix("10.0.0.0/8")} })
	for _, c := range []struct{ remote, xff, want string }{
		{"192.0.2.9:1", "203.0.113.5", "192.0.2.9"},            // not a proxy: header ignored
		{"10.0.0.2:1", "203.0.113.5", "203.0.113.5"},           // trusted proxy
		{"10.0.0.2:1", "1.1.1.1, 203.0.113.5", "203.0.113.5"},  // spoofed first hop ignored
		{"10.0.0.2:1", "203.0.113.5, 10.0.0.3", "203.0.113.5"}, // two proxies
		{"10.0.0.2:1", "junk", "10.0.0.2"},                     // nonsense
	} {
		r := httptest.NewRequest("GET", "/", nil)
		r.RemoteAddr = c.remote
		r.Header.Set("X-Forwarded-For", c.xff)
		if got := a.clientIP(r); got != c.want {
			t.Error(c, got)
		}
	}
}

// signIn returns the session cookie and the CSRF token of the pages.
func signIn(t *testing.T, a *App, ip, pw string, withCSRF bool) (*httptest.ResponseRecorder, *http.Cookie) {
	t.Helper()
	w := serve(a, httptest.NewRequest("GET", "/login", nil))
	pre := w.Result().Cookies()[0]
	form := url.Values{"password": {pw}}
	if withCSRF {
		form.Set("csrf", pre.Value)
	}
	r := httptest.NewRequest("POST", "/login", strings.NewReader(form.Encode()))
	r.RemoteAddr = ip + ":1"
	r.Header.Set("Content-Type", "application/x-www-form-urlencoded")
	r.AddCookie(pre)
	w = serve(a, r)
	for _, c := range w.Result().Cookies() {
		if c.Name == cookieName {
			return w, c
		}
	}
	return w, nil
}

func get(a *App, c *http.Cookie, path string) *httptest.ResponseRecorder {
	r := httptest.NewRequest("GET", path, nil)
	if c != nil {
		r.AddCookie(c)
	}
	return serve(a, r)
}

func TestLoginCSRFThrottle(t *testing.T) {
	a := newApp(t, nil)
	for _, p := range []string{"/", "/sessions", "/errors", "/session/0000000000000000", "/session/0000000000000000/export.zip"} {
		if w := get(a, nil, p); w.Code != 303 || w.Header().Get("Location") != "/login" {
			t.Fatal(p, w.Code)
		}
	}
	if w, c := signIn(t, a, "192.0.2.2", password, false); w.Code != 403 || c != nil {
		t.Fatal("no CSRF token: ", w.Code)
	}
	for range failPerIP {
		if w, _ := signIn(t, a, "192.0.2.3", "bad", true); w.Code != 401 {
			t.Fatal(w.Code)
		}
	}
	if w, c := signIn(t, a, "192.0.2.3", password, true); w.Code != 429 || c != nil {
		t.Fatal("not throttled: ", w.Code)
	}
	w, c := signIn(t, a, "192.0.2.4", password, true)
	if w.Code != 303 || c == nil || !c.Secure || !c.HttpOnly || c.SameSite != http.SameSiteStrictMode {
		t.Fatal(w.Code, c)
	}
	page := get(a, c, "/")
	h := page.Header()
	if page.Code != 200 || h.Get("Cache-Control") != "no-store" || !strings.Contains(h.Get("Content-Security-Policy"), "default-src 'none'") {
		t.Fatal(page.Code, h)
	}
	csrf := regexp.MustCompile(`name="csrf" value="([0-9a-f]{64})"`).FindStringSubmatch(page.Body.String())[1]
	out := func(tok string) int {
		r := httptest.NewRequest("POST", "/logout", strings.NewReader(url.Values{"csrf": {tok}}.Encode()))
		r.Header.Set("Content-Type", "application/x-www-form-urlencoded")
		r.AddCookie(c)
		return serve(a, r).Code
	}
	if out("wrong") != 403 || get(a, c, "/").Code != 200 {
		t.Fatal("logout without token")
	}
	if out(csrf) != 303 || get(a, c, "/").Code != 303 {
		t.Fatal("logout")
	}
}

func TestPagesAndEscaping(t *testing.T) {
	a := newApp(t, nil)
	evil := `<script>alert(1)</script>"><img src=x onerror=alert(2)>`
	j := synth.New("evil", 0, time.Now().UnixMilli(), 0)
	j.Session = synth.ID("evil", 16)
	j.Ev(10, "session.join", "info", synth.M{"host": true, "players": 2, "mode": evil})
	j.Ev(20, "player.join", "info", synth.M{"p": 1, "player": evil})
	j.Ev(30, "log", "error", synth.M{"msg": evil})
	j.Ev(40, "bug", "warn", synth.M{"text": evil, "region": evil})
	j.Ev(50, "desync", "warn", synth.M{"what": evil, "obj": evil})
	j.Ev(60, evil, evil, synth.M{evil: evil})
	solo := synth.New("solo", 0, time.Now().UnixMilli(), 0)
	solo.Ev(10, "log", "error", synth.M{"msg": evil})
	for _, r := range []synth.Run{j.Run, solo.Run} {
		if c := send(t, a, r, "events", r.Lines); c != 201 {
			t.Fatal(c)
		}
	}
	a.IndexPending(context.Background())
	_, c := signIn(t, a, "192.0.2.5", password, true)
	for _, p := range []string{"/", "/sessions", "/errors", "/session/" + j.Session, "/run/" + solo.Run.Run,
		"/session/" + j.Session + "?all=1&raw=1&q=" + url.QueryEscape(evil) + "&k=log&lv=error&page=2",
		"/sessions?q=" + url.QueryEscape(evil) + "&version=1.0.0-rc.3&player=ab&session=c&kind=log&lv=error&from=2020-01-01&to=2099-01-01"} {
		w := get(a, c, p)
		body := w.Body.String()
		if w.Code != 200 || !strings.HasSuffix(strings.TrimSpace(body), "</html>") {
			t.Fatal(p, w.Code, body)
		}
		if strings.Contains(body, "<script>alert") || strings.Contains(body, "<img src=x") {
			t.Fatal("unescaped on ", p)
		}
	}
	if !strings.Contains(get(a, c, "/session/"+j.Session).Body.String(), "&lt;script&gt;") {
		t.Fatal("text missing")
	}
	list := get(a, c, "/sessions?session="+j.Session[:6]).Body.String()
	if !strings.Contains(list, "/session/"+j.Session) {
		t.Fatal("session filter")
	}
	if strings.Contains(get(a, c, "/sessions?from=2099-01-01").Body.String(), "/session/"+j.Session) {
		t.Fatal("date filter")
	}
	for _, p := range []string{"/session/zz", "/session/0000000000000000", "/run/" + synth.ID("none", 32)} {
		if w := get(a, c, p); w.Code != 404 {
			t.Fatal(p, w.Code)
		}
	}
}

func TestExportZip(t *testing.T) {
	relay := t.TempDir()
	a := newApp(t, func(c *Config) { c.RelayDir = relay })
	runs := story(t, a, 3, "j")
	var first int64
	a.db.QueryRow(`SELECT min(ts) FROM events`).Scan(&first)
	at := func(ms int64) string { return time.UnixMilli(ms).UTC().Format(time.RFC3339) }
	os.WriteFile(filepath.Join(relay, "relay.log"), []byte(at(first+60_000)+" peer 203.0.113.7:47000 joined\n"+
		at(first-86400_000)+" yesterday\n"), 0o600)
	_, c := signIn(t, a, "192.0.2.6", password, true)
	w := get(a, c, "/session/"+synth.ID("sessionj", 16)+"/export.zip")
	if w.Code != 200 || w.Header().Get("Content-Type") != "application/zip" {
		t.Fatal(w.Code)
	}
	z, err := zip.NewReader(bytes.NewReader(w.Body.Bytes()), int64(w.Body.Len()))
	if err != nil {
		t.Fatal(err)
	}
	got := map[string]string{}
	for _, f := range z.File {
		r, _ := f.Open()
		b, _ := io.ReadAll(r)
		got[f.Name] = string(b)
	}
	want := []string{"timeline.jsonl", "net.csv", "bugs.json", "errors.json", "version.json", "RESUME.md", "relais/relay.log"}
	for _, r := range runs {
		want = append(want, "journaux/"+r.Player+"-"+r.Run+".jsonl", "logs/"+r.Player+"-"+r.Run+".log")
	}
	for _, n := range want {
		if got[n] == "" {
			t.Error("missing ", n)
		}
	}
	for n, has := range map[string]string{"relais/relay.log": "<ip>", "net.csv": "rtt_ms", "bugs.json": "0badcafe",
		"errors.json": "reward_twice", "version.json": "1.0.0-rc.3", "RESUME.md": "CRASH", "timeline.jsonl": "ts_adj"} {
		if !strings.Contains(got[n], has) {
			t.Error(n, "lacks", has)
		}
	}
	if strings.Contains(got["relais/relay.log"], "203.0.113.7") || strings.Contains(got["relais/relay.log"], "yesterday") {
		t.Error(got["relais/relay.log"])
	}
	if !strings.Contains(got["RESUME.md"], "Journal manquant") {
		t.Error("missing player not in summary")
	}
	// merged and in order
	last := int64(0)
	for _, l := range strings.Split(strings.TrimSpace(got["timeline.jsonl"]), "\n") {
		var e event
		if err := json.Unmarshal([]byte(l), &e); err != nil {
			t.Fatal(err, l)
		}
		if e.int("ts_adj") < last {
			t.Fatal("timeline order")
		}
		last = e.int("ts_adj")
	}
}

func TestScrub(t *testing.T) {
	for in, gone := range map[string]string{
		"peer 203.0.113.7:47000":                     "203.0.113.7",
		"peer [2001:db8::1]:47000":                   "2001:db8",
		"link fe80::1ff:fe23:4567:890a%eth0 up":      "fe80",
		"mail someone.x+y@example.org now":           "example.org",
		`open C:\Users\Some Person\AppData\log.txt`:  "Some Person",
		"open c:/users/jdoe/x":                       "jdoe",
		"open /home/jdoe/.config":                    "jdoe",
		"Room code: QWERTYUI":                        "QWERTYUI",
		"joined with K7PQ2MXA":                       "K7PQ2MXA",
		`[coop] player 0 is called "Some One"`:       "Some One",
		"identity: player 2 (Some One) is known, as": "Some One",
		"token=abcd1234efgh":                         "abcd1234efgh",
		"Authorization: Bearer abcdef123456":         "abcdef123456",
		"key blob 9f8e7d6c5b4a39281706f5e4d3c2b1a00": "9f8e7d6c5b4a39281706",
	} {
		if out := mask(in, true); strings.Contains(out, gone) {
			t.Errorf("%q -> %q", in, out)
		}
	}
	for _, keep := range []string{"std::vector::add failed", "at 12:34:56 version 1.0.0-rc.3", "join code set",
		"DgnObj_DungeonElevator_A_Large_01 moved", "error code 4", "0x7ff612340000", "DISABLED"} {
		if out := mask(keep, true); out != keep {
			t.Errorf("%q -> %q", keep, out)
		}
	}
	line := `{"k":"log","run":"` + synth.ID("r", 32) + `","s":"` + synth.ID("s", 16) + `","tx":"K7PQ2MXA","n":12345678901234567,` +
		`"msg":"a<b from 198.51.100.4 in C:\\Users\\jdoe\\x","near":[{"name":"mail a@b.example"}]}`
	out := string(scrubLine([]byte(line)))
	for _, s := range []string{"198.51.100.4", "jdoe", "a@b.example"} {
		if strings.Contains(out, s) {
			t.Error("kept", s, out)
		}
	}
	for _, s := range []string{synth.ID("r", 32), synth.ID("s", 16), "K7PQ2MXA", "12345678901234567", "a<b"} {
		if !strings.Contains(out, s) {
			t.Error("lost", s, out)
		}
	}
	// Stored files are scrubbed, log parts too.
	a := newApp(t, nil)
	r := synth.Story(2, 1_800_000_000_000, "k")[0]
	if c := send(t, a, r, "log", []string{"connect to 198.51.100.4", "damaged \xff line"}); c != 201 {
		t.Fatal(c)
	}
	l, _ := filepath.Glob(filepath.Join(a.cfg.DataDir, "files", r.Run, "log-*"))
	f, _ := os.Open(l[0])
	defer f.Close()
	zr, _ := gzip.NewReader(f)
	b, _ := io.ReadAll(zr)
	if strings.Contains(string(b), "198.51") || !strings.Contains(string(b), "<ip>") {
		t.Fatal(string(b))
	}
}

func TestSlowSendersDoNotBlockOthers(t *testing.T) {
	a := newApp(t, nil)
	runs := synth.Story(2, 1_800_000_000_000, "slow")
	var wg sync.WaitGroup
	var ends []*io.PipeWriter
	for range maxReceivingIP {
		pr, pw := io.Pipe()
		ends = append(ends, pw)
		req, _ := synth.Request("http://x", runs[0], "events", runs[0].Lines, "")
		req.Body, req.ContentLength, req.RemoteAddr = pr, -1, "198.51.100.7:1"
		wg.Add(1)
		go func() { defer wg.Done(); serve(a, req) }()
		pw.Write([]byte{0x1f}) // read: this one is being received
	}
	req, _ := synth.Request("http://x", runs[0], "events", runs[0].Lines, "")
	req.RemoteAddr = "198.51.100.7:2"
	if c := serve(a, req).Code; c != 429 {
		t.Fatal("one address, too many at once: ", c)
	}
	if c := send(t, a, runs[1], "events", runs[1].Lines); c != 201 {
		t.Fatal("another player was kept out: ", c)
	}
	for _, pw := range ends {
		pw.CloseWithError(io.ErrUnexpectedEOF)
	}
	wg.Wait()
	if a.receiving.all != 0 || len(a.receiving.by) != 0 || files(a, "tmp/*") != 0 {
		t.Fatal("not let go")
	}
}

func TestTooManySessionsInOneRun(t *testing.T) {
	st := &runStats{members: map[string]*member{}}
	for i := range maxSessions + 50 {
		st.collect(event{}, "net", fmt.Sprintf("%016x", i), 1)
	}
	if len(st.members) != maxSessions || !st.truncated {
		t.Fatal(len(st.members), st.truncated)
	}
}
