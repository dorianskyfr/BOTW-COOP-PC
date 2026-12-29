package app

import (
	"os"
	"path/filepath"
	"time"
)

// remove drops a run's rows and files, then refreshes its sessions. The caller holds the run lock.
func (a *App) remove(run string) error {
	sessions, err := a.strings(`SELECT s FROM members WHERE run=?`, run)
	if err != nil {
		return err
	}
	tx, err := a.db.Begin()
	if err != nil {
		return err
	}
	defer tx.Rollback()
	for _, t := range []string{"events", "members", "findings", "parts", "runs"} {
		if _, err := tx.Exec(`DELETE FROM `+t+` WHERE run=?`, run); err != nil {
			return err
		}
	}
	if err := tx.Commit(); err != nil {
		return err
	}
	if err := os.RemoveAll(filepath.Join(a.cfg.DataDir, "files", run)); err != nil {
		return err
	}
	for _, s := range sessions {
		if err := a.analyzeSession(s); err != nil {
			return err
		}
	}
	return nil
}

func (a *App) strings(q string, args ...any) (out []string, err error) {
	rows, err := a.db.Query(q, args...)
	if err != nil {
		return nil, err
	}
	defer rows.Close()
	for rows.Next() {
		var s string
		if err := rows.Scan(&s); err != nil {
			return nil, err
		}
		out = append(out, s)
	}
	return out, rows.Err()
}

// usage is the disk taken by the reports and the live part of the database.
func (a *App) usage() int64 {
	var files, pages, free, size int64
	a.db.QueryRow(`SELECT coalesce(sum(size),0) FROM parts`).Scan(&files)
	a.db.QueryRow(`PRAGMA page_count`).Scan(&pages)
	a.db.QueryRow(`PRAGMA freelist_count`).Scan(&free)
	a.db.QueryRow(`PRAGMA page_size`).Scan(&size)
	return files + (pages-free)*size
}

// Purge applies the retention and the disk limit (oldest first), then tidies up.
func (a *App) Purge() error {
	a.purgeMu.Lock()
	defer a.purgeMu.Unlock()
	drop := func(run string) error {
		defer a.lockRun(run)()
		return a.remove(run)
	}
	old, err := a.strings(`SELECT run FROM runs WHERE updated<?`, a.now().Add(-a.cfg.retention()).UnixMilli())
	if err != nil {
		return err
	}
	for _, run := range old {
		if err := drop(run); err != nil {
			return err
		}
	}
	for a.usage() > a.cfg.MaxDisk {
		runs, err := a.strings(`SELECT run FROM runs ORDER BY updated LIMIT 1`)
		if err != nil {
			return err
		}
		if len(runs) == 0 {
			break
		}
		if err := drop(runs[0]); err != nil {
			return err
		}
	}
	a.sweep()
	if _, err := a.db.Exec(`PRAGMA incremental_vacuum`); err != nil {
		return err
	}
	_, err = a.db.Exec(`PRAGMA wal_checkpoint(TRUNCATE)`)
	return err
}

// sweep removes abandoned temporary files and files no row points to.
func (a *App) sweep() {
	stale := func(p string) bool {
		st, err := os.Stat(p)
		return err == nil && time.Since(st.ModTime()) > time.Hour
	}
	tmp, _ := filepath.Glob(filepath.Join(a.cfg.DataDir, "tmp", "up-*"))
	for _, p := range tmp {
		if stale(p) {
			os.Remove(p)
		}
	}
	files, _ := filepath.Glob(filepath.Join(a.cfg.DataDir, "files", "*", "*.gz"))
	for _, p := range files {
		if !stale(p) {
			continue
		}
		var n int
		err := a.db.QueryRow(`SELECT count(*) FROM parts WHERE run=? AND file=?`, filepath.Base(filepath.Dir(p)), filepath.Base(p)).Scan(&n)
		if err == nil && n == 0 {
			os.Remove(p)
		}
	}
}
