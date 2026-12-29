// Package app is the diagnostics server: ingest, index, dashboard, export (see ../../../CONTRACT.md).
package app

import (
	"context"
	"database/sql"
	"encoding/json"
	"log"
	"net"
	"net/http"
	"net/netip"
	"net/url"
	"os"
	"path/filepath"
	"strings"
	"sync"
	"time"

	_ "modernc.org/sqlite"
)

type App struct {
	cfg  Config
	db   *sql.DB
	now  func() time.Time
	wake chan struct{}

	runLocks  [64]sync.Mutex
	analyzeMu sync.Mutex
	purgeMu   sync.Mutex
	busy      sync.Map // runs being parsed

	ipLimit, playerLimit *limiter
	ingestSlots          chan struct{}
	receiving            inFlight
	auth                 *auth
}

// auto_vacuum must precede WAL to apply to a new database.
const pragmas = "?_pragma=auto_vacuum(2)&_pragma=busy_timeout(20000)&_pragma=journal_mode(WAL)" +
	"&_pragma=synchronous(NORMAL)&_txlock=immediate"

const schema = `
CREATE TABLE IF NOT EXISTS runs(run TEXT PRIMARY KEY, player TEXT NOT NULL, received INTEGER, updated INTEGER,
 final INTEGER DEFAULT 0, reason TEXT DEFAULT '', del_hash TEXT DEFAULT '', mod TEXT DEFAULT '', proto INTEGER DEFAULT 0,
 os TEXT DEFAULT '', start_ts INTEGER DEFAULT 0, end_ts INTEGER DEFAULT 0, has_end INTEGER DEFAULT 0,
 parsed INTEGER DEFAULT 0, lines INTEGER DEFAULT 0, holes INTEGER DEFAULT 0, damaged INTEGER DEFAULT 0,
 lost INTEGER DEFAULT 0, truncated INTEGER DEFAULT 0,
 rtt_sum REAL DEFAULT 0, rtt_n INTEGER DEFAULT 0, rtt_max REAL DEFAULT 0, loss_sum REAL DEFAULT 0, loss_n INTEGER DEFAULT 0,
 loss_max REAL DEFAULT 0, fps_sum REAL DEFAULT 0, fps_n INTEGER DEFAULT 0, fps_min REAL DEFAULT 0, ms_max REAL DEFAULT 0,
 cpu_max REAL DEFAULT 0, mem_max REAL DEFAULT 0);
CREATE TABLE IF NOT EXISTS parts(run TEXT, part TEXT, sha TEXT, raw_len INTEGER, size INTEGER, file TEXT,
 dirty INTEGER, PRIMARY KEY(run,part));
CREATE TABLE IF NOT EXISTS events(run TEXT, n INTEGER, ts INTEGER, s TEXT, p INTEGER, k TEXT, lv TEXT, fp TEXT, j TEXT);
CREATE INDEX IF NOT EXISTS events_s ON events(s,ts);
CREATE INDEX IF NOT EXISTS events_run ON events(run,ts);
CREATE INDEX IF NOT EXISTS events_k ON events(k,s);
CREATE INDEX IF NOT EXISTS events_fp ON events(fp) WHERE fp<>'';
CREATE TABLE IF NOT EXISTS members(run TEXT, s TEXT, me INTEGER, players INTEGER, host INTEGER, mode TEXT,
 first_ts INTEGER, last_ts INTEGER, off INTEGER DEFAULT 0, off_known INTEGER DEFAULT 0, PRIMARY KEY(run,s));
CREATE INDEX IF NOT EXISTS members_s ON members(s);
CREATE TABLE IF NOT EXISTS findings(s TEXT, run TEXT, type TEXT, ts INTEGER, obj TEXT, detail TEXT);
CREATE INDEX IF NOT EXISTS findings_s ON findings(s);
CREATE INDEX IF NOT EXISTS findings_run ON findings(run);
`

// New opens the data folder. Call Start to run the background workers.
func New(cfg Config) (*App, error) {
	for _, d := range []string{"files", "tmp"} {
		if err := os.MkdirAll(filepath.Join(cfg.DataDir, d), 0o700); err != nil {
			return nil, err
		}
	}
	dbPath := filepath.ToSlash(filepath.Join(cfg.DataDir, "diag.db"))
	db, err := sql.Open("sqlite", "file:"+(&url.URL{Path: dbPath}).EscapedPath()+pragmas)
	if err != nil {
		return nil, err
	}
	db.SetMaxOpenConns(8)
	if _, err := db.Exec(schema); err != nil {
		db.Close()
		return nil, err
	}
	a := &App{cfg: cfg, db: db, now: time.Now, wake: make(chan struct{}, 1),
		ipLimit: newLimiter(cfg.RateIP), playerLimit: newLimiter(cfg.RatePlayer),
		ingestSlots: make(chan struct{}, 4)}
	a.auth = newAuth(cfg.PasswordHash)
	return a, nil
}

func (a *App) Close() error { return a.db.Close() }

// Start runs the index workers and the hourly purge until ctx ends.
func (a *App) Start(ctx context.Context) *sync.WaitGroup {
	wg := &sync.WaitGroup{}
	wg.Add(3)
	for range 2 {
		go func() {
			defer wg.Done()
			tick := time.NewTicker(10 * time.Second)
			defer tick.Stop()
			for {
				a.IndexPending(ctx)
				select {
				case <-ctx.Done():
					return
				case <-a.wake:
				case <-tick.C:
				}
			}
		}()
	}
	go func() {
		defer wg.Done()
		tick := time.NewTicker(time.Hour)
		defer tick.Stop()
		for {
			if err := a.Purge(); err != nil {
				log.Print("purge: ", err)
			}
			select {
			case <-ctx.Done():
				return
			case <-tick.C:
			}
		}
	}()
	return wg
}

func (a *App) signal() {
	select {
	case a.wake <- struct{}{}:
	default:
	}
}

func (a *App) lockRun(run string) func() {
	h := 0
	for _, c := range []byte(run) {
		h = h*31 + int(c)
	}
	m := &a.runLocks[uint(h)%uint(len(a.runLocks))]
	m.Lock()
	return m.Unlock
}

func (a *App) Handler() http.Handler {
	mux := http.NewServeMux()
	mux.HandleFunc("GET /v1/health", a.health)
	mux.HandleFunc("POST /v1/reports/{run}/{part}", a.ingest)
	mux.HandleFunc("DELETE /v1/reports/{run}", a.delete)
	a.webRoutes(mux)
	return http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		h := w.Header()
		h.Set("Content-Security-Policy", "default-src 'none'; style-src 'self'; script-src 'self'; img-src 'self'; "+
			"form-action 'self'; base-uri 'none'; frame-ancestors 'none'")
		h.Set("X-Content-Type-Options", "nosniff")
		h.Set("X-Frame-Options", "DENY")
		h.Set("Referrer-Policy", "same-origin")
		h.Set("Cache-Control", "no-store")
		mux.ServeHTTP(w, r)
	})
}

func (a *App) health(w http.ResponseWriter, r *http.Request) {
	if err := a.db.PingContext(r.Context()); err != nil {
		http.Error(w, "database", http.StatusServiceUnavailable)
		return
	}
	writeJSON(w, http.StatusOK, map[string]any{"ok": true, "retention_days": a.cfg.RetentionDays})
}

func writeJSON(w http.ResponseWriter, code int, v any) {
	w.Header().Set("Content-Type", "application/json")
	w.WriteHeader(code)
	json.NewEncoder(w).Encode(v)
}

// clientIP is only a rate-limit key: never stored, never logged.
func (a *App) clientIP(r *http.Request) string {
	host, _, err := net.SplitHostPort(r.RemoteAddr)
	if err != nil {
		host = r.RemoteAddr
	}
	trusted := func(s string) bool {
		ip, err := netip.ParseAddr(s)
		if err != nil {
			return false
		}
		for _, p := range a.cfg.TrustedProxy {
			if p.Contains(ip.Unmap()) {
				return true
			}
		}
		return false
	}
	if !trusted(host) {
		return host
	}
	// Right to left: the first hop our proxies did not add themselves.
	hops := strings.Split(strings.Join(r.Header.Values("X-Forwarded-For"), ","), ",")
	for i := len(hops) - 1; i >= 0; i-- {
		h := strings.TrimSpace(hops[i])
		if _, err := netip.ParseAddr(h); err != nil {
			break
		}
		host = h
		if !trusted(h) {
			break
		}
	}
	return host
}
