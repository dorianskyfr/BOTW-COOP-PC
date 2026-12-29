package app

import (
	"bytes"
	"database/sql"
	"embed"
	"encoding/json"
	"fmt"
	"html/template"
	"io/fs"
	"log"
	"net/http"
	"net/url"
	"slices"
	"sort"
	"strconv"
	"strings"
	"time"
)

//go:embed templates static
var assets embed.FS

const pageSize = 200

var pages = map[string]*template.Template{}

func init() {
	funcs := template.FuncMap{
		"date": func(ms int64) string {
			if ms <= 0 {
				return "–"
			}
			return time.UnixMilli(ms).UTC().Format("2006-01-02 15:04:05")
		},
		"clock": func(ms int64) string { return time.UnixMilli(ms).UTC().Format("15:04:05.000") },
		"dur":   duration,
		"short": short,
		"kind":  func(v any) string { return findingNames[fmt.Sprint(v)] },
		"num":   func(f float64) string { return strconv.FormatFloat(f, 'f', 1, 64) },
	}
	for _, n := range []string{"login", "overview", "sessions", "session", "errors"} {
		pages[n] = template.Must(template.New("base.html").Funcs(funcs).ParseFS(assets, "templates/base.html", "templates/"+n+".html"))
	}
}

func duration(ms int64) string {
	d := time.Duration(max(ms, 0)) * time.Millisecond
	if d >= time.Hour {
		return fmt.Sprintf("%d h %02d min", int(d.Hours()), int(d.Minutes())%60)
	}
	return fmt.Sprintf("%d min %02d s", int(d.Minutes()), int(d.Seconds())%60)
}

type page struct {
	Title, CSRF string
	Data        any
}

func (a *App) render(w http.ResponseWriter, code int, name string, p page) {
	var b bytes.Buffer
	if err := pages[name].Execute(&b, p); err != nil {
		log.Print("template: ", err)
		http.Error(w, "page error", http.StatusInternalServerError)
		return
	}
	w.Header().Set("Content-Type", "text/html; charset=utf-8")
	w.WriteHeader(code)
	w.Write(b.Bytes())
}

func (a *App) webRoutes(mux *http.ServeMux) {
	static, _ := fs.Sub(assets, "static")
	mux.Handle("GET /static/", http.StripPrefix("/static/", http.FileServerFS(static)))
	mux.HandleFunc("GET /login", a.loginGet)
	mux.HandleFunc("POST /login", a.loginPost)
	mux.HandleFunc("POST /logout", a.logout)
	mux.HandleFunc("GET /{$}", a.private(a.overview))
	mux.HandleFunc("GET /sessions", a.private(a.sessions))
	mux.HandleFunc("GET /errors", a.private(a.errorsPage))
	mux.HandleFunc("GET /session/{id}", a.private(a.sessionPage))
	mux.HandleFunc("GET /run/{id}", a.private(a.sessionPage))
	mux.HandleFunc("GET /session/{id}/export.zip", a.private(a.export))
	mux.HandleFunc("GET /run/{id}/export.zip", a.private(a.export))
}

// rows runs a query and returns each line as column -> value, for the templates.
func (a *App) rows(q string, args ...any) ([]map[string]any, error) {
	rs, err := a.db.Query(q, args...)
	if err != nil {
		return nil, err
	}
	defer rs.Close()
	cols, err := rs.Columns()
	if err != nil {
		return nil, err
	}
	var out []map[string]any
	for rs.Next() {
		vals := make([]any, len(cols))
		ptrs := make([]any, len(cols))
		for i := range vals {
			ptrs[i] = &vals[i]
		}
		if err := rs.Scan(ptrs...); err != nil {
			return nil, err
		}
		m := map[string]any{}
		for i, c := range cols {
			m[c] = vals[i]
		}
		out = append(out, m)
	}
	return out, rs.Err()
}

// query collects several results and keeps the first error.
type query struct {
	a   *App
	err error
}

func (q *query) all(s string, args ...any) []map[string]any {
	out, err := q.a.rows(s, args...)
	if q.err == nil {
		q.err = err
	}
	return out
}

func (q *query) one(s string, args ...any) map[string]any {
	if r := q.all(s, args...); len(r) > 0 {
		return r[0]
	}
	return map[string]any{}
}

func (a *App) fail(w http.ResponseWriter, err error) {
	log.Print("page: ", err)
	http.Error(w, "database error", http.StatusInternalServerError)
}

const crashSQL = `(r.parsed=1 AND r.final=1 AND r.has_end=0)`

const sessionSQL = `SELECT m.s s, min(m.first_ts) start, max(m.last_ts)-min(m.first_ts) dur, count(DISTINCT r.player) players,
 max(m.players) expected, group_concat(DISTINCT r.mod) versions, sum(` + crashSQL + `) crashes, sum(r.holes+r.lost) holes,
 (SELECT count(*) FROM events e WHERE e.s=m.s AND e.lv='error') errors,
 (SELECT count(*) FROM events e WHERE e.k='bug' AND e.s=m.s) bugs,
 (SELECT count(*) FROM findings f WHERE f.s=m.s) findings
 FROM members m JOIN runs r ON r.run=m.run`

func (a *App) overview(w http.ResponseWriter, r *http.Request, s login) {
	q := &query{a: a}
	sessions := q.all(sessionSQL + ` GROUP BY m.s ORDER BY start DESC`)
	var total, longest, missing, incomplete int64
	sizes := map[int64]int{}
	var durs []int64
	for _, x := range sessions {
		d, n := x["dur"].(int64), x["players"].(int64)
		total, longest = total+d, max(longest, d)
		durs = append(durs, d)
		sizes[n]++
		lack := max(x["expected"].(int64)-n, 0)
		missing += lack
		if lack > 0 || x["holes"].(int64) > 0 || x["crashes"].(int64) > 0 {
			incomplete++
		}
	}
	slices.Sort(durs)
	var median, mean int64
	if len(durs) > 0 {
		median, mean = durs[len(durs)/2], total/int64(len(durs))
	}
	var sizeRows []map[string]any
	for n, c := range sizes {
		sizeRows = append(sizeRows, map[string]any{"players": n, "count": c})
	}
	sort.Slice(sizeRows, func(i, j int) bool { return sizeRows[i]["players"].(int64) < sizeRows[j]["players"].(int64) })

	counts := q.one(`SELECT (SELECT count(*) FROM runs) runs, (SELECT count(DISTINCT player) FROM runs) players,
		(SELECT count(*) FROM runs r WHERE ` + crashSQL + `) crashes,
		(SELECT count(*) FROM events WHERE k='bug') bugs,
		(SELECT count(*) FROM events WHERE k='physfix') physfix,
		(SELECT count(*) FROM events WHERE k='reconnect') reconnects,
		(SELECT count(*) FROM findings WHERE type='desync') desyncs,
		(SELECT count(*) FROM findings WHERE type='authority') authority,
		(SELECT count(*) FROM findings WHERE type='reward_lost') reward_lost,
		(SELECT count(*) FROM findings WHERE type='reward_twice') reward_twice,
		(SELECT count(*) FROM findings WHERE type='item_twice')+
		(SELECT count(*) FROM events WHERE k='item' AND lv IN ('warn','error')) inventory`)
	perf := q.one(`SELECT coalesce(sum(rtt_sum)/nullif(sum(rtt_n),0),0.0)*1.0 rtt, coalesce(max(rtt_max),0)*1.0 rtt_max,
		coalesce(sum(loss_sum)/nullif(sum(loss_n),0),0.0)*1.0 loss, coalesce(max(loss_max),0)*1.0 loss_max,
		coalesce(sum(fps_sum)/nullif(sum(fps_n),0),0.0)*1.0 fps, coalesce(min(nullif(fps_min,0)),0)*1.0 fps_min,
		coalesce(max(ms_max),0)*1.0 ms_max, coalesce(max(cpu_max),0)*1.0 cpu_max, coalesce(max(mem_max),0)*1.0 mem_max FROM runs`)
	data := map[string]any{
		"Sessions": len(sessions), "Incomplete": incomplete, "Missing": missing, "Counts": counts, "Perf": perf,
		"Median": median, "Mean": mean, "Longest": longest, "Sizes": sizeRows,
		"Recent": sessions[:min(10, len(sessions))],
		"Versions": q.all(`SELECT r.mod mod, count(*) runs, count(DISTINCT r.player) players, sum(` + crashSQL + `) crashes
			FROM runs r GROUP BY r.mod ORDER BY max(r.updated) DESC`),
		"Errors": q.all(`SELECT fp, count(*) n, count(DISTINCT run) runs FROM events WHERE fp<>'' GROUP BY fp ORDER BY n DESC LIMIT 10`),
		"Crashes": q.all(`SELECT r.run run, r.player player, r.mod mod, r.end_ts ts, r.reason reason FROM runs r WHERE ` +
			crashSQL + ` ORDER BY r.end_ts DESC LIMIT 20`),
	}
	if q.err != nil {
		a.fail(w, q.err)
		return
	}
	a.render(w, 200, "overview", page{Title: "Vue d'ensemble", CSRF: s.csrf, Data: data})
}

// likeArg searches for text as written: % and _ lose their meaning (use with ESCAPE '\').
func likeArg(s string) string {
	return "%" + strings.NewReplacer(`\`, `\\`, `%`, `\%`, `_`, `\_`).Replace(s) + "%"
}

func day(s string) (int64, bool) {
	t, err := time.ParseInLocation("2006-01-02", s, time.UTC)
	return t.UnixMilli(), err == nil
}

func (a *App) sessions(w http.ResponseWriter, r *http.Request, s login) {
	v := r.URL.Query()
	f := map[string]string{}
	for _, k := range []string{"version", "session", "player", "kind", "q", "lv", "from", "to"} {
		f[k] = cut(strings.TrimSpace(v.Get(k)), 200)
	}
	// Conditions on a session (m.s) and on a run outside any session (r.run).
	var sw, rw []string
	var sa, ra []any
	both := func(sessionCond, runCond string, arg any) {
		sw, rw = append(sw, sessionCond), append(rw, runCond)
		sa, ra = append(sa, arg), append(ra, arg)
	}
	member := `m.s IN (SELECT m2.s FROM members m2 JOIN runs r2 ON r2.run=m2.run WHERE `
	if f["version"] != "" {
		both(member+`r2.mod=?)`, `r.mod=?`, f["version"])
	}
	if f["player"] != "" {
		both(member+`r2.player LIKE ? ESCAPE '\')`, `r.player LIKE ? ESCAPE '\'`, likeArg(f["player"]))
	}
	if f["session"] != "" {
		sw, sa = append(sw, `m.s LIKE ? ESCAPE '\'`), append(sa, likeArg(f["session"]))
		rw = append(rw, "0")
	}
	ev := func(cond string, arg any) {
		both(`m.s IN (SELECT s FROM events WHERE `+cond+`)`, `r.run IN (SELECT run FROM events WHERE `+cond+`)`, arg)
	}
	if f["kind"] != "" {
		ev(`k=?`, f["kind"])
	}
	if f["q"] != "" {
		ev(`fp<>'' AND fp LIKE ? ESCAPE '\'`, likeArg(f["q"]))
	}
	if f["lv"] != "" {
		ev(`lv=?`, f["lv"])
	}
	having := []string{}
	var ha []any
	if t, ok := day(f["from"]); ok {
		having, ha = append(having, "start>=?"), append(ha, t)
		rw, ra = append(rw, "r.start_ts>=?"), append(ra, t)
	}
	if t, ok := day(f["to"]); ok {
		having, ha = append(having, "start<?"), append(ha, t+86400_000)
		rw, ra = append(rw, "r.start_ts<?"), append(ra, t+86400_000)
	}
	sq := sessionSQL
	if len(sw) > 0 {
		sq += " WHERE " + strings.Join(sw, " AND ")
	}
	sq += " GROUP BY m.s"
	if len(having) > 0 {
		sq += " HAVING " + strings.Join(having, " AND ")
	}
	q := &query{a: a}
	data := map[string]any{"F": f,
		"Sessions": q.all(sq+" ORDER BY start DESC LIMIT 300", append(sa, ha...)...),
		"Versions": q.all(`SELECT DISTINCT mod FROM runs WHERE mod<>'' ORDER BY mod`),
		"Kinds":    q.all(`SELECT DISTINCT k FROM events ORDER BY k`),
		"Solo": q.all(`SELECT r.run run, r.player player, r.mod mod, r.start_ts start, max(r.end_ts-r.start_ts,0) dur,
			`+crashSQL+` crash, r.parsed parsed FROM runs r WHERE `+strings.Join(append(rw,
			"NOT EXISTS(SELECT 1 FROM members m WHERE m.run=r.run)"), " AND ")+` ORDER BY r.received DESC LIMIT 100`, ra...),
	}
	if q.err != nil {
		a.fail(w, q.err)
		return
	}
	a.render(w, 200, "sessions", page{Title: "Sessions", CSRF: s.csrf, Data: data})
}

func (a *App) errorsPage(w http.ResponseWriter, r *http.Request, s login) {
	q := &query{a: a}
	data := q.all(`SELECT fp, count(*) n, count(DISTINCT run) runs, count(DISTINCT nullif(s,'')) sessions, max(ts) last,
		max(lv='error') error, min(s) example, min(run) run FROM events WHERE fp<>'' GROUP BY fp ORDER BY n DESC LIMIT 200`)
	if q.err != nil {
		a.fail(w, q.err)
		return
	}
	a.render(w, 200, "errors", page{Title: "Erreurs", CSRF: s.csrf, Data: data})
}

// scope is what a timeline shows: a session, or one run.
type scope struct {
	id, col string // col: "s" or "run"
}

func scopeOf(r *http.Request) (scope, bool) {
	id := r.PathValue("id")
	if strings.HasPrefix(r.URL.Path, "/run/") {
		return scope{id, "run"}, reRun.MatchString(id)
	}
	return scope{id, "s"}, reSession.MatchString(id)
}

func (s scope) path() string {
	if s.col == "s" {
		return "/session/" + s.id
	}
	return "/run/" + s.id
}

// members of the scope, in player-number order; the index gives each its colour.
func (a *App) membersOf(sc scope) ([]map[string]any, error) {
	cond, on := "m.s=?", "m.run=r.run"
	if sc.col == "run" {
		cond = "r.run=?"
	}
	join := "members m JOIN runs r ON " + on
	if sc.col == "run" {
		join = "runs r LEFT JOIN members m ON " + on
	}
	list, err := a.rows(`SELECT r.run run, r.player player, coalesce(m.me,-1) me, coalesce(m.host,0) host, coalesce(m.off,0) off,
		coalesce(m.off_known,0) off_known, coalesce(m.players,0) players, coalesce(m.mode,'') mode, r.mod mod, r.proto proto, r.os os,
		r.final final, r.reason reason, r.has_end has_end, r.parsed parsed, `+crashSQL+` crash, r.holes holes, r.lost lost,
		r.damaged damaged, r.truncated truncated, r.end_ts end_ts,
		EXISTS(SELECT 1 FROM parts p WHERE p.run=r.run AND p.part='events') events,
		EXISTS(SELECT 1 FROM parts p WHERE p.run=r.run AND p.part='log') log
		FROM `+join+` WHERE `+cond+` GROUP BY r.run ORDER BY me, r.start_ts, r.run`, sc.id)
	for i, m := range list {
		m["color"] = i % 8
	}
	return list, err
}

// missing lists who was announced in the session but sent no journal.
func (a *App) missing(sc scope, members []map[string]any) (named []string, unnamed int, err error) {
	if sc.col != "s" {
		return nil, 0, nil
	}
	have := map[string]bool{}
	var expected int64
	for _, m := range members {
		have[m["player"].(string)] = true
		expected = max(expected, m["players"].(int64))
	}
	joins, err := a.strings(`SELECT DISTINCT j FROM events WHERE s=? AND k='player.join'`, sc.id)
	if err != nil {
		return nil, 0, err
	}
	seen := map[string]bool{}
	for _, j := range joins {
		var e event
		if json.Unmarshal([]byte(j), &e) == nil {
			if p := e.str("player"); p != "" && !have[p] && !seen[p] {
				seen[p] = true
				named = append(named, p)
			}
		}
	}
	sort.Strings(named)
	return named, max(int(expected)-len(have)-len(named), 0), nil
}

type line struct {
	Run, K, Lv, Text, Player string
	Ts, Raw, P               int64
	Color                    any
}

type filter struct {
	run, k, lv, q string
	from, to      int64
	all, raw      bool
	offset, limit int
}

// timeline reads events of every player on one clock (host's when offsets are known).
func (a *App) timeline(sc scope, f filter, members []map[string]any) ([]line, error) {
	t := "e.ts+coalesce(m.off,0)"
	if f.raw {
		t = "e.ts"
	}
	where, args := []string{"e." + sc.col + "=?"}, []any{sc.id}
	add := func(cond string, v ...any) { where, args = append(where, cond), append(args, v...) }
	if f.run != "" {
		add("e.run=?", f.run)
	}
	if f.k != "" {
		add("e.k=?", f.k)
	}
	if f.lv != "" {
		add("e.lv=?", f.lv)
	}
	if f.q != "" {
		add(`e.j LIKE ? ESCAPE '\'`, likeArg(f.q))
	}
	if f.from != 0 {
		add(t+">=?", f.from)
	}
	if f.to != 0 {
		add(t+"<=?", f.to)
	}
	if !f.all && f.k == "" {
		add("e.k NOT IN ('net','perf') AND e.lv<>'debug'")
	}
	args = append(args, f.limit, f.offset)
	rs, err := a.db.Query(`SELECT e.run,`+t+` t,e.ts,e.k,e.lv,e.p,e.j FROM events e LEFT JOIN members m ON m.run=e.run AND m.s=e.s
		WHERE `+strings.Join(where, " AND ")+` ORDER BY t,e.run,e.n LIMIT ? OFFSET ?`, args...)
	if err != nil {
		return nil, err
	}
	defer rs.Close()
	byRun := map[string]map[string]any{}
	for _, m := range members {
		byRun[m["run"].(string)] = m
	}
	var out []line
	for rs.Next() {
		var l line
		var j string
		var k, lv sql.NullString
		if err := rs.Scan(&l.Run, &l.Ts, &l.Raw, &k, &lv, &l.P, &j); err != nil {
			return nil, err
		}
		l.K, l.Lv, l.Text = k.String, lv.String, summary(j)
		if m := byRun[l.Run]; m != nil {
			l.Color, l.Player = m["color"], m["player"].(string)
		}
		out = append(out, l)
	}
	return out, rs.Err()
}

// summary shows the keys of an event that are not already in other columns.
func summary(j string) string {
	var e event
	if json.Unmarshal([]byte(j), &e) != nil {
		return cut(j, 600)
	}
	var keys []string
	for k := range e {
		switch k {
		case "ts", "up", "n", "k", "lv", "s":
		default:
			keys = append(keys, k)
		}
	}
	sort.Strings(keys)
	var b strings.Builder
	for _, k := range keys {
		fmt.Fprintf(&b, "%s=%s  ", k, e.text(k))
	}
	return cut(strings.TrimSpace(b.String()), 600)
}

func (a *App) sessionPage(w http.ResponseWriter, r *http.Request, s login) {
	sc, ok := scopeOf(r)
	if !ok {
		http.NotFound(w, r)
		return
	}
	members, err := a.membersOf(sc)
	if err != nil {
		a.fail(w, err)
		return
	}
	if len(members) == 0 {
		http.NotFound(w, r)
		return
	}
	v := r.URL.Query()
	n := func(k string) int64 { x, _ := strconv.ParseInt(v.Get(k), 10, 64); return x }
	pg := int(min(max(n("page"), 1), 100000))
	f := filter{run: v.Get("run"), k: cut(v.Get("k"), 32), lv: cut(v.Get("lv"), 8), q: cut(v.Get("q"), 200),
		from: n("from"), to: n("to"), all: v.Get("all") == "1", raw: v.Get("raw") == "1",
		offset: (pg - 1) * pageSize, limit: pageSize + 1}
	lines, err := a.timeline(sc, f, members)
	if err != nil {
		a.fail(w, err)
		return
	}
	more := len(lines) > pageSize
	lines = lines[:min(len(lines), pageSize)]
	link := func(p int) string {
		x := url.Values{}
		for k := range v {
			x.Set(k, v.Get(k))
		}
		x.Set("page", strconv.Itoa(p))
		return sc.path() + "?" + x.Encode() + "#chrono"
	}
	// Each bug mark with what every player saw a minute before and after it.
	marks, err := a.timeline(sc, filter{k: "bug", raw: f.raw, limit: 20}, members)
	if err != nil {
		a.fail(w, err)
		return
	}
	type mark struct {
		line
		Context []line
		Link    string
	}
	var bugs []mark
	for _, m := range marks {
		win := filter{from: m.Ts - 60_000, to: m.Ts + 60_000, all: true, raw: f.raw, limit: 500}
		ctx, err := a.timeline(sc, win, members)
		if err != nil {
			a.fail(w, err)
			return
		}
		x := url.Values{"from": {strconv.FormatInt(win.from, 10)}, "to": {strconv.FormatInt(win.to, 10)}, "all": {"1"}}
		if f.raw {
			x.Set("raw", "1")
		}
		bugs = append(bugs, mark{line: m, Context: ctx, Link: sc.path() + "?" + x.Encode() + "#chrono"})
	}
	q := &query{a: a}
	cond := "s=?"
	if sc.col == "run" {
		cond = "run=?"
	}
	found := q.all(`SELECT type,ts,obj,detail,run FROM findings WHERE `+cond+` ORDER BY ts LIMIT 500`, sc.id)
	kinds := q.all(`SELECT DISTINCT k FROM events WHERE `+sc.col+`=? ORDER BY k`, sc.id)
	named, unnamed, err := a.missing(sc, members)
	if err != nil || q.err != nil {
		a.fail(w, fmt.Errorf("%v %v", err, q.err))
		return
	}
	title := "Session " + sc.id
	if sc.col == "run" {
		title = "Partie " + short(sc.id)
	}
	data := map[string]any{"Path": sc.path(), "Members": members, "Lines": lines, "Page": pg, "Bugs": bugs, "Findings": found,
		"Kinds": kinds, "Missing": named, "Unnamed": unnamed,
		"F": map[string]any{"run": f.run, "k": f.k, "lv": f.lv, "q": f.q, "all": f.all, "raw": f.raw}}
	if pg > 1 {
		data["Prev"] = link(pg - 1)
	}
	if more {
		data["Next"] = link(pg + 1)
	}
	a.render(w, 200, "session", page{Title: title, CSRF: s.csrf, Data: data})
}
