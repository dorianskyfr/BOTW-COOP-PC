package app

import (
	"bufio"
	"compress/gzip"
	"context"
	"database/sql"
	"encoding/json"
	"errors"
	"log"
	"os"
	"path/filepath"
	"regexp"
	"strconv"
)

const (
	maxIndexed = 500_000 // events per run kept in the database; the file keeps them all
	maxJSON    = 8 << 10
	batchSize  = 2000
)

var (
	reSession = regexp.MustCompile(`^[0-9a-f]{16}$`)
	reVary    = regexp.MustCompile(`0x[0-9a-fA-F]+|\b[0-9a-fA-F]*\d[0-9a-fA-F]*\b|\d+(?:\.\d+)?`)
	errStale  = errors.New("replaced or deleted while indexing")
)

type event map[string]any

func (e event) str(k string) string { s, _ := e[k].(string); return s }
func (e event) num(k string) (float64, bool) {
	f, ok := e[k].(float64)
	return f, ok
}
func (e event) int(k string) int64 { f, _ := e.num(k); return int64(f) }

// text shows a value of any type.
func (e event) text(k string) string {
	switch v := e[k].(type) {
	case nil:
		return ""
	case string:
		return v
	case float64:
		return strconv.FormatFloat(v, 'f', -1, 64)
	}
	b, _ := json.Marshal(e[k])
	return string(b)
}

func cut(s string, n int) string {
	if r := []rune(s); len(r) > n {
		return string(r[:n])
	}
	return s
}

// fingerprint groups errors that differ only by numbers or addresses.
func fingerprint(e event) string {
	msg := e.str("msg")
	if msg == "" {
		msg = e.str("k")
		for _, k := range []string{"op", "what", "why", "reason", "detail"} {
			if v := e.text(k); v != "" {
				msg += " " + v
			}
		}
	}
	return cut(reVary.ReplaceAllString(msg, "#"), 200)
}

// IndexPending indexes every journal that changed.
func (a *App) IndexPending(ctx context.Context) {
	runs, err := a.strings(`SELECT run FROM parts WHERE dirty=1 AND part='events'`)
	if err != nil {
		log.Print("index: ", err)
		return
	}
	for _, run := range runs {
		if ctx.Err() != nil {
			return
		}
		if _, taken := a.busy.LoadOrStore(run, true); taken {
			continue
		}
		var file string
		if a.db.QueryRow(`SELECT file FROM parts WHERE run=? AND part='events' AND dirty=1`, run).Scan(&file) == nil {
			err := a.index(run, file)
			if err != nil && !errors.Is(err, errStale) {
				log.Printf("index %s: %v", run, err)
				a.db.Exec(`UPDATE parts SET dirty=0 WHERE run=? AND part='events' AND file=?`, run, file)
			}
		}
		a.busy.Delete(run)
	}
}

type member struct {
	me, players, host int64
	mode              string
	first, last       int64
}

type runStats struct {
	mod, os, proto                          any
	start, end, lines, holes, damaged, lost int64
	hasEnd, truncated                       bool
	rttSum, rttMax, lossSum, lossMax        float64
	fpsSum, fpsMin, msMax, cpuMax, memMax   float64
	rttN, lossN, fpsN                       int64
	members                                 map[string]*member
}

// inTx runs f in one write transaction, only while the run still has this file.
func (a *App) inTx(run, file string, f func(*sql.Tx) error) error {
	tx, err := a.db.Begin()
	if err != nil {
		return err
	}
	defer tx.Rollback()
	var n int
	if err := tx.QueryRow(`SELECT count(*) FROM parts WHERE run=? AND part='events' AND file=?`, run, file).Scan(&n); err != nil {
		return err
	}
	if n == 0 {
		return errStale
	}
	if err := f(tx); err != nil {
		return err
	}
	return tx.Commit()
}

func (a *App) index(run, file string) error {
	f, err := os.Open(filepath.Join(a.cfg.DataDir, "files", run, file))
	if errors.Is(err, os.ErrNotExist) {
		return errStale
	} else if err != nil {
		return err
	}
	defer f.Close()
	zr, err := gzip.NewReader(f)
	if err != nil {
		return err
	}
	before, err := a.strings(`SELECT s FROM members WHERE run=?`, run)
	if err != nil {
		return err
	}
	if err := a.inTx(run, file, func(tx *sql.Tx) error {
		_, err := tx.Exec(`DELETE FROM events WHERE run=?`, run)
		return err
	}); err != nil {
		return err
	}

	st := &runStats{members: map[string]*member{}}
	var batch [][]any
	flush := func() error {
		err := a.inTx(run, file, func(tx *sql.Tx) error {
			ins, err := tx.Prepare(`INSERT INTO events(run,n,ts,s,p,k,lv,fp,j) VALUES(?,?,?,?,?,?,?,?,?)`)
			if err != nil {
				return err
			}
			defer ins.Close()
			for _, row := range batch {
				if _, err := ins.Exec(row...); err != nil {
					return err
				}
			}
			return nil
		})
		batch = batch[:0]
		return err
	}
	br := bufio.NewScanner(zr)
	br.Buffer(make([]byte, 64<<10), maxLine*2) // scrubbing may lengthen a line a little
	var lastN, stored int64
	for br.Scan() {
		var e event
		if json.Unmarshal(br.Bytes(), &e) != nil || e.str("k") == "" {
			st.damaged++
			continue
		}
		k, ts := cut(e.str("k"), 32), e.int("ts")
		if k == "head" {
			st.mod, st.os, st.proto = cut(e.text("mod"), 40), cut(e.text("os"), 20), e.int("proto")
			st.start, st.end = ts, max(st.end, ts)
			continue
		}
		st.lines++
		if n := e.int("n"); n > lastN {
			st.holes += n - lastN - 1
			lastN = n
		}
		st.end = max(st.end, ts)
		st.hasEnd = k == "end"
		s := e.str("s")
		if !reSession.MatchString(s) {
			s = ""
		}
		p := int64(-1)
		if v, ok := e.num("p"); ok {
			p = int64(v)
		}
		st.collect(e, k, s, ts)
		if stored >= maxIndexed {
			st.truncated = true
			continue
		}
		stored++
		lv, fp := cut(e.str("lv"), 8), ""
		if k != "bug" && (lv == "error" || lv == "warn" || k == "log") { // a bug mark is not an error
			fp = fingerprint(e)
		}
		j := br.Text()
		if len(j) > maxJSON {
			b, _ := json.Marshal(map[string]any{"ts": ts, "k": k, "lv": lv, "truncated": true, "msg": cut(e.str("msg"), 1000)})
			j = string(b)
		}
		batch = append(batch, []any{run, e.int("n"), ts, s, p, k, lv, fp, j})
		if len(batch) >= batchSize {
			if err := flush(); err != nil {
				return err
			}
		}
	}
	if err := br.Err(); err != nil {
		return err
	}
	if err := flush(); err != nil {
		return err
	}
	err = a.inTx(run, file, func(tx *sql.Tx) error {
		_, err := tx.Exec(`UPDATE runs SET parsed=1, mod=?, os=?, proto=?, start_ts=?, end_ts=?, has_end=?, lines=?, holes=?,
			damaged=?, lost=?, truncated=?, rtt_sum=?, rtt_n=?, rtt_max=?, loss_sum=?, loss_n=?, loss_max=?, fps_sum=?, fps_n=?,
			fps_min=?, ms_max=?, cpu_max=?, mem_max=? WHERE run=?`,
			orEmpty(st.mod), orEmpty(st.os), st.proto, st.start, st.end, st.hasEnd, st.lines, st.holes, st.damaged, st.lost,
			st.truncated, st.rttSum, st.rttN, st.rttMax, st.lossSum, st.lossN, st.lossMax, st.fpsSum, st.fpsN, st.fpsMin,
			st.msMax, st.cpuMax, st.memMax, run)
		if err == nil {
			_, err = tx.Exec(`DELETE FROM members WHERE run=?`, run)
		}
		for s, m := range st.members {
			if err == nil {
				_, err = tx.Exec(`INSERT INTO members(run,s,me,players,host,mode,first_ts,last_ts) VALUES(?,?,?,?,?,?,?,?)`,
					run, s, m.me, m.players, m.host, m.mode, m.first, m.last)
			}
		}
		if err == nil {
			_, err = tx.Exec(`UPDATE parts SET dirty=0 WHERE run=? AND part='events'`, run)
		}
		return err
	})
	if err != nil {
		return err
	}
	seen := map[string]bool{}
	for s := range st.members {
		seen[s] = true
	}
	for _, s := range before {
		seen[s] = true
	}
	for s := range seen {
		if err := a.analyzeSession(s); err != nil {
			return err
		}
	}
	return a.analyzeSolo(run)
}

func orEmpty(v any) any {
	if v == nil {
		return ""
	}
	return v
}

// maxSessions is more than one evening of play ever joins; a file with more is not one.
const maxSessions = 200

// collect gathers the run totals and its session memberships.
func (st *runStats) collect(e event, k, s string, ts int64) {
	switch k {
	case "net":
		if v, ok := e.num("rtt"); ok {
			st.rttSum, st.rttN, st.rttMax = st.rttSum+v, st.rttN+1, max(st.rttMax, v)
		}
		if v, ok := e.num("loss"); ok {
			st.lossSum, st.lossN, st.lossMax = st.lossSum+v, st.lossN+1, max(st.lossMax, v)
		}
	case "perf":
		if v, ok := e.num("fps"); ok {
			if st.fpsN == 0 || v < st.fpsMin {
				st.fpsMin = v
			}
			st.fpsSum, st.fpsN = st.fpsSum+v, st.fpsN+1
		}
		for key, to := range map[string]*float64{"ms_max": &st.msMax, "cpu": &st.cpuMax, "mem": &st.memMax} {
			if v, ok := e.num(key); ok {
				*to = max(*to, v)
			}
		}
	case "lost":
		st.lost += e.int("count")
	}
	if s == "" {
		return
	}
	m := st.members[s]
	if m == nil {
		if len(st.members) >= maxSessions {
			st.truncated = true
			return
		}
		m = &member{me: -1, first: ts, last: ts}
		st.members[s] = m
	}
	m.first, m.last = min(m.first, ts), max(m.last, ts)
	if v, ok := e.num("me"); ok {
		m.me = int64(v)
	}
	if k == "session.join" {
		m.players = max(m.players, e.int("players"))
		m.mode = cut(e.str("mode"), 16)
		if h, _ := e["host"].(bool); h {
			m.host = 1
		}
	}
}
