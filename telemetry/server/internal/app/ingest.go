package app

import (
	"bufio"
	"compress/gzip"
	"crypto/sha256"
	"crypto/subtle"
	"database/sql"
	"encoding/hex"
	"encoding/json"
	"errors"
	"io"
	"log"
	"net/http"
	"os"
	"path/filepath"
	"regexp"
	"strconv"
	"strings"
	"time"
)

var (
	reRun    = regexp.MustCompile(`^[0-9a-f]{32}$`)
	rePlayer = regexp.MustCompile(`^[0-9a-f]{16}$`)
	reHash   = regexp.MustCompile(`^[0-9a-f]{64}$`)
	reasons  = map[string]bool{"quit": true, "leave": true, "launcher": true, "lost": true, "crash": true, "interval": true}

	errTooBig  = errors.New("unpacked report too large")
	errInvalid = errors.New("not a valid report")
)

const (
	maxLine  = 256 << 10 // longer lines are damage: dropped
	maxLines = 4_000_000 // a 256 MB journal has under 2 million
)

type upload struct {
	run, part, player, sha, reason, delHash string
	final                                   bool
}

// Temporary upload files are always closed and removed; a renamed one is already gone.
func (a *App) tempFile() (*os.File, func(), error) {
	f, err := os.CreateTemp(filepath.Join(a.cfg.DataDir, "tmp"), "up-*")
	if err != nil {
		return nil, nil, err
	}
	return f, func() { f.Close(); os.Remove(f.Name()) }, nil
}

func tooMany(w http.ResponseWriter, wait time.Duration) {
	w.Header().Set("Retry-After", strconv.Itoa(int(wait/time.Second)+1))
	http.Error(w, "too many requests", http.StatusTooManyRequests)
}

func (a *App) ingest(w http.ResponseWriter, r *http.Request) {
	if ok, wait := a.ipLimit.allow(a.clientIP(r), a.now()); !ok {
		tooMany(w, wait)
		return
	}
	if k := a.cfg.IngestKey; k != "" {
		got, want := sha256.Sum256([]byte(r.Header.Get("X-Report-Key"))), sha256.Sum256([]byte(k))
		if subtle.ConstantTimeCompare(got[:], want[:]) != 1 {
			http.Error(w, "key needed or wrong", http.StatusUnauthorized)
			return
		}
	}
	u := upload{run: r.PathValue("run"), part: r.PathValue("part"), player: r.Header.Get("X-Report-Player"),
		sha: strings.ToLower(r.Header.Get("X-Report-Sha256")), reason: r.Header.Get("X-Report-Reason"),
		delHash: strings.ToLower(r.Header.Get("X-Report-Delete-Hash")), final: r.Header.Get("X-Report-Final") == "1"}
	final := r.Header.Get("X-Report-Final")
	if !reRun.MatchString(u.run) || (u.part != "events" && u.part != "log") || !rePlayer.MatchString(u.player) ||
		!reHash.MatchString(u.sha) || (u.delHash != "" && !reHash.MatchString(u.delHash)) ||
		(final != "" && final != "0" && final != "1") {
		http.Error(w, "bad request", http.StatusBadRequest)
		return
	}
	if !reasons[u.reason] {
		u.reason = "" // a newer launcher may know more reasons
	}
	if ok, wait := a.playerLimit.allow(u.player, a.now()); !ok {
		tooMany(w, wait)
		return
	}
	if r.ContentLength > a.cfg.MaxBody {
		http.Error(w, "too large", http.StatusRequestEntityTooLarge)
		return
	}
	ip := a.clientIP(r)
	if !a.receiving.enter(ip, maxReceivingIP) {
		tooMany(w, 30*time.Second)
		return
	}
	defer a.receiving.leave(ip)
	http.NewResponseController(w).SetReadDeadline(time.Now().Add(maxReceive)) // not every writer can: the server's own limit holds
	code, err := a.store(u, http.MaxBytesReader(w, r.Body, a.cfg.MaxBody))
	if err != nil && code >= 500 {
		log.Printf("ingest %s/%s: %v", u.run, u.part, err)
	}
	if code >= 400 {
		msg := http.StatusText(code)
		if err != nil && code < 500 {
			msg = err.Error()
		}
		http.Error(w, msg, code)
		return
	}
	writeJSON(w, code, map[string]bool{"ok": true})
}

// store returns the HTTP status of the contract.
func (a *App) store(u upload, body io.Reader) (int, error) {
	in, done, err := a.tempFile()
	if err != nil {
		return 500, err
	}
	defer done()
	h := sha256.New()
	if _, err := io.Copy(in, io.TeeReader(body, h)); err != nil {
		var big *http.MaxBytesError
		if errors.As(err, &big) {
			return 413, errors.New("too large")
		}
		return 503, err // cut connection: try again
	}
	if hex.EncodeToString(h.Sum(nil)) != u.sha {
		return 400, errors.New("sha-256 does not match")
	}

	// Already there: only the final flag may be news.
	unlock := a.lockRun(u.run)
	var have string
	a.db.QueryRow(`SELECT sha FROM parts WHERE run=? AND part=?`, u.run, u.part).Scan(&have)
	if have == u.sha {
		defer unlock()
		return a.touch(u)
	}
	unlock()

	// Only the work takes a slot, never the wait for a slow sender.
	select {
	case a.ingestSlots <- struct{}{}:
		defer func() { <-a.ingestSlots }()
	case <-time.After(20 * time.Second):
		return 503, errors.New("busy")
	}
	out, done2, err := a.tempFile()
	if err != nil {
		return 500, err
	}
	defer done2()
	rawLen, err := a.clean(u, in, out)
	switch {
	case errors.Is(err, errTooBig):
		return 413, err
	case errors.Is(err, errInvalid):
		return 400, err
	case err != nil:
		return 500, err
	}
	if err := out.Sync(); err != nil {
		return 500, err
	}
	size, err := out.Seek(0, io.SeekEnd)
	if err != nil {
		return 500, err
	}
	if err := out.Close(); err != nil {
		return 500, err
	}

	code, err := a.commit(u, out.Name(), rawLen, size)
	if code == 201 {
		a.signal()
		if a.usage() > a.cfg.MaxDisk {
			if err := a.Purge(); err != nil {
				log.Print("purge: ", err)
			}
		}
	}
	return code, err
}

func (a *App) commit(u upload, tmp string, rawLen, size int64) (int, error) {
	defer a.lockRun(u.run)()
	var player string
	err := a.db.QueryRow(`SELECT player FROM runs WHERE run=?`, u.run).Scan(&player)
	if err != nil && err != sql.ErrNoRows {
		return 500, err
	}
	if err == nil && player != u.player {
		return 400, errors.New("run belongs to another player")
	}
	var oldLen int64
	var oldFile string
	err = a.db.QueryRow(`SELECT raw_len,file FROM parts WHERE run=? AND part=?`, u.run, u.part).Scan(&oldLen, &oldFile)
	if err != nil && err != sql.ErrNoRows {
		return 500, err
	}
	if err == nil && rawLen <= oldLen {
		return a.touch(u) // a longer version is stored
	}
	dir := filepath.Join(a.cfg.DataDir, "files", u.run) // run is validated hex
	if err := os.MkdirAll(dir, 0o700); err != nil {
		return 500, err
	}
	name := u.part + "-" + u.sha[:16] + ".gz"
	if err := os.Rename(tmp, filepath.Join(dir, name)); err != nil {
		return 500, err
	}
	now := a.now().UnixMilli()
	tx, err := a.db.Begin()
	if err != nil {
		return 500, err
	}
	defer tx.Rollback()
	// The delete hash is taken only when the run is created: nobody can claim it later.
	_, err = tx.Exec(`INSERT INTO runs(run,player,received,updated,final,reason,del_hash) VALUES(?,?,?,?,?,?,?)
		ON CONFLICT(run) DO UPDATE SET updated=excluded.updated, final=max(final,excluded.final),
		reason=CASE WHEN excluded.reason<>'' AND excluded.final>=final THEN excluded.reason ELSE reason END`,
		u.run, u.player, now, now, u.final, u.reason, u.delHash)
	if err == nil {
		_, err = tx.Exec(`INSERT OR REPLACE INTO parts(run,part,sha,raw_len,size,file,dirty) VALUES(?,?,?,?,?,?,?)`,
			u.run, u.part, u.sha, rawLen, size, name, u.part == "events")
	}
	if err == nil {
		err = tx.Commit()
	}
	if err != nil {
		if name != oldFile {
			os.Remove(filepath.Join(dir, name))
		}
		return 500, err
	}
	if oldFile != "" && oldFile != name {
		os.Remove(filepath.Join(dir, oldFile)) // a failure leaves an orphan for the purge
	}
	return 201, nil
}

func (a *App) touch(u upload) (int, error) {
	var player string
	if err := a.db.QueryRow(`SELECT player FROM runs WHERE run=?`, u.run).Scan(&player); err != nil {
		return 500, err
	}
	if player != u.player {
		return 400, errors.New("run belongs to another player")
	}
	if u.final {
		_, err := a.db.Exec(`UPDATE runs SET final=1, updated=?, reason=CASE WHEN ?<>'' THEN ? ELSE reason END WHERE run=?`,
			a.now().UnixMilli(), u.reason, u.reason, u.run)
		if err != nil {
			return 500, err
		}
	}
	return 200, nil
}

// clean unpacks in (bounded), checks it, scrubs it line by line and repacks it into out.
func (a *App) clean(u upload, in *os.File, out io.Writer) (int64, error) {
	if _, err := in.Seek(0, io.SeekStart); err != nil {
		return 0, err
	}
	zr, err := gzip.NewReader(in)
	if err != nil {
		return 0, errInvalid
	}
	src := &counter{r: zr, max: a.cfg.MaxUnpacked}
	br := bufio.NewReaderSize(src, maxLine)
	zw, _ := gzip.NewWriterLevel(out, gzip.BestSpeed)
	bw := bufio.NewWriter(zw)
	first, long, lines := true, false, 0
	for {
		line, err := br.ReadSlice('\n')
		if err == bufio.ErrBufferFull {
			long = true
			continue
		}
		if err != nil && err != io.EOF {
			if errors.Is(err, errTooBig) {
				return 0, err
			}
			return 0, errInvalid
		}
		if lines++; lines > maxLines {
			return 0, errTooBig
		}
		if long {
			long, line = false, nil
			if first && u.part == "events" {
				return 0, errInvalid
			}
		}
		text := []byte(strings.TrimRight(string(line), "\r\n"))
		if len(text) > 0 {
			if u.part == "events" {
				if first && !headOK(text, u) {
					return 0, errInvalid
				}
				text = scrubLine(text)
			} else {
				text = []byte(mask(string(text), true))
			}
			first = false
			bw.Write(text)
			bw.WriteByte('\n')
		}
		if err == io.EOF {
			break
		}
	}
	if first {
		return 0, errInvalid // empty
	}
	if err := bw.Flush(); err != nil {
		return 0, err
	}
	return src.n, zw.Close()
}

func headOK(line []byte, u upload) bool {
	var h struct {
		K      string `json:"k"`
		V      int    `json:"v"`
		Run    string `json:"run"`
		Player string `json:"player"`
	}
	return json.Unmarshal(line, &h) == nil && h.K == "head" && h.V >= 1 && h.Run == u.run && h.Player == u.player
}

// counter stops a zip bomb.
type counter struct {
	r      io.Reader
	n, max int64
}

func (c *counter) Read(p []byte) (int, error) {
	n, err := c.r.Read(p)
	c.n += int64(n)
	if c.n > c.max {
		return 0, errTooBig
	}
	return n, err
}

func (a *App) delete(w http.ResponseWriter, r *http.Request) {
	if ok, wait := a.ipLimit.allow(a.clientIP(r), a.now()); !ok {
		tooMany(w, wait)
		return
	}
	run, tok := r.PathValue("run"), r.Header.Get("X-Report-Delete")
	raw, err := hex.DecodeString(tok)
	if !reRun.MatchString(run) || err != nil || len(raw) != 32 {
		http.Error(w, "bad request", http.StatusBadRequest)
		return
	}
	defer a.lockRun(run)()
	var want string
	if err := a.db.QueryRow(`SELECT del_hash FROM runs WHERE run=?`, run).Scan(&want); err == sql.ErrNoRows {
		http.Error(w, "unknown report", http.StatusNotFound)
		return
	} else if err != nil {
		http.Error(w, "database", http.StatusInternalServerError)
		return
	}
	// The contract does not say whether the hash is over the hex text or the bytes: both are accepted.
	text, bin := sha256.Sum256([]byte(tok)), sha256.Sum256(raw)
	ok := subtle.ConstantTimeCompare([]byte(hex.EncodeToString(text[:])), []byte(want)) |
		subtle.ConstantTimeCompare([]byte(hex.EncodeToString(bin[:])), []byte(want))
	if ok != 1 {
		http.Error(w, "wrong value", http.StatusUnauthorized)
		return
	}
	if err := a.remove(run); err != nil {
		log.Printf("delete %s: %v", run, err)
		http.Error(w, "database", http.StatusInternalServerError)
		return
	}
	w.WriteHeader(http.StatusNoContent)
}
