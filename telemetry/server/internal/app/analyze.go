package app

import (
	"encoding/json"
	"slices"
	"sort"
	"strings"
)

// Cross-player analysis of one session: clock offsets and findings.

const (
	skewNoise   = 1500 // ms: join handshakes blur smaller offsets
	conflictMin = 3000 // ms two journals must disagree on an owner
)

type row struct {
	run string
	ts  int64
	k   string
	e   event
}

type finding struct {
	run, typ, obj, detail string
	ts                    int64
}

func (a *App) events(where string, arg any) ([]row, error) {
	rs, err := a.db.Query(`SELECT run,ts,k,j FROM events WHERE `+where+
		` AND k IN ('session.join','player.join','authority','object','reward','item','desync') ORDER BY ts,n`, arg)
	if err != nil {
		return nil, err
	}
	defer rs.Close()
	var out []row
	for rs.Next() {
		var r row
		var j string
		if err := rs.Scan(&r.run, &r.ts, &r.k, &j); err != nil {
			return nil, err
		}
		if json.Unmarshal([]byte(j), &r.e) == nil {
			out = append(out, r)
		}
	}
	return out, rs.Err()
}

type peer struct {
	run, player string
	me, host    int64
	last        int64
	off         int64
	known       bool
}

func (a *App) peers(s string) (map[string]*peer, error) {
	rs, err := a.db.Query(`SELECT m.run,r.player,m.me,m.host,m.last_ts FROM members m JOIN runs r ON r.run=m.run WHERE m.s=?`, s)
	if err != nil {
		return nil, err
	}
	defer rs.Close()
	out := map[string]*peer{}
	for rs.Next() {
		p := &peer{}
		if err := rs.Scan(&p.run, &p.player, &p.me, &p.host, &p.last); err != nil {
			return nil, err
		}
		out[p.run] = p
	}
	return out, rs.Err()
}

// offsets estimates each guest's clock against the host's: the host logs player.join about when
// that guest logs session.join. Without such a pair the raw UTC time is kept (known=false).
func offsets(peers map[string]*peer, evs []row) {
	var host *peer
	for _, p := range peers {
		if p.host == 1 && (host == nil || p.run < host.run) {
			host = p
		}
	}
	if host == nil {
		return
	}
	host.known = true
	for _, p := range peers {
		if p == host {
			continue
		}
		var seen, joined []int64
		for _, r := range evs {
			switch {
			case r.run == host.run && r.k == "player.join":
				who := r.e.str("player")
				if who == p.player || (who == "" && p.me >= 0 && r.e["p"] != nil && r.e.int("p") == p.me) {
					seen = append(seen, r.ts)
				}
			case r.run == p.run && r.k == "session.join":
				joined = append(joined, r.ts)
			}
		}
		if len(seen) == 0 || len(joined) == 0 {
			continue
		}
		if len(seen) != len(joined) { // rejoins that do not line up: trust the first
			seen, joined = seen[:1], joined[:1]
		}
		d := make([]int64, len(seen))
		for i := range seen {
			d[i] = seen[i] - joined[i]
		}
		slices.Sort(d)
		p.known = true
		if v := d[len(d)/2]; v >= skewNoise || v <= -skewNoise {
			p.off = v
		}
	}
}

// findings looks for desyncs and broken transactions in time-ordered events.
func findings(evs []row, lastSeen map[string]int64) []finding {
	var out []finding
	add := func(r row, typ, obj, detail string) {
		out = append(out, finding{run: r.run, typ: typ, obj: cut(obj, 80), detail: cut(detail, 300), ts: r.ts})
	}
	once := map[string]bool{}
	gifts := map[string]string{}
	type view struct {
		owner map[string]string // run -> owner it believes
		since int64             // start of the disagreement, 0 when they agree
		name  string
		done  bool
	}
	views := map[string]*view{}
	describe := func(v *view) (string, bool) {
		var parts []string
		owners := map[string]bool{}
		for run, o := range v.owner {
			owners[o] = true
			parts = append(parts, short(run)+" voit le joueur "+o)
		}
		sort.Strings(parts)
		return v.name + " : " + strings.Join(parts, ", "), len(owners) > 1
	}
	report := func(obj string, v *view, until int64) {
		if v.since == 0 || v.done || until-v.since < conflictMin {
			return
		}
		d, _ := describe(v)
		out = append(out, finding{typ: "authority", obj: cut(obj, 80), detail: cut(d, 300), ts: v.since})
		v.done = true
	}
	for _, r := range evs {
		e := r.e
		tx, item, op := e.text("tx"), e.text("item"), e.str("op")
		key := r.k + "|" + r.run + "|" + tx + "|" + item
		switch r.k {
		case "desync":
			add(r, "desync", e.text("obj"), strings.TrimSpace(e.text("what")+" "+e.text("name")+" "+e.text("detail")+" d="+e.text("d")))
		case "reward":
			switch {
			case op == "lost":
				add(r, "reward_lost", tx, item+" ("+e.text("src")+")")
			case op == "twice" || (op == "give" && tx != "" && once[key]):
				add(r, "reward_twice", tx, item+" ("+e.text("src")+")")
			}
			if op == "give" {
				once[key] = true
			}
		case "item":
			if op != "add" || tx == "" {
				continue
			}
			if once[key] {
				add(r, "item_twice", tx, item+" ajouté deux fois au même joueur")
			}
			once[key] = true
			if e.str("src") == "gift" { // one gift, one receiver
				g := tx + "|" + item
				if first, ok := gifts[g]; ok && first != r.run {
					add(r, "item_twice", tx, item+" (don) reçu par deux joueurs")
				}
				gifts[g] = r.run
			}
		case "object":
			if op == "destroy" {
				delete(views, e.text("obj"))
			}
		case "authority":
			obj := e.text("obj")
			if obj == "" || e["to"] == nil {
				continue
			}
			v := views[obj]
			if v == nil {
				v = &view{owner: map[string]string{}}
				views[obj] = v
			}
			report(obj, v, r.ts)
			v.owner[r.run] = e.text("to")
			if n := e.text("name"); n != "" {
				v.name = n
			}
			if _, differ := describe(v); !differ {
				v.since, v.done = 0, false
			} else if v.since == 0 {
				v.since = r.ts
			}
		}
	}
	for obj, v := range views { // still disagreeing when a journal stops
		until := int64(0)
		for run := range v.owner {
			if t := lastSeen[run]; until == 0 || t < until {
				until = t
			}
		}
		report(obj, v, until)
	}
	sort.SliceStable(out, func(i, j int) bool { return out[i].ts < out[j].ts })
	return out
}

func short(id string) string {
	if len(id) > 8 {
		return id[:8]
	}
	return id
}

func (a *App) analyzeSession(s string) error {
	a.analyzeMu.Lock()
	defer a.analyzeMu.Unlock()
	peers, err := a.peers(s)
	if err != nil {
		return err
	}
	evs, err := a.events(`s=?`, s)
	if err != nil {
		return err
	}
	offsets(peers, evs)
	for i := range evs {
		if p := peers[evs[i].run]; p != nil {
			evs[i].ts += p.off
		}
	}
	sort.SliceStable(evs, func(i, j int) bool { return evs[i].ts < evs[j].ts })
	last := map[string]int64{}
	for run, p := range peers {
		last[run] = p.last + p.off
	}
	tx, err := a.db.Begin()
	if err != nil {
		return err
	}
	defer tx.Rollback()
	for run, p := range peers {
		if _, err := tx.Exec(`UPDATE members SET off=?, off_known=? WHERE run=? AND s=?`, p.off, p.known, run, s); err != nil {
			return err
		}
	}
	if _, err := tx.Exec(`DELETE FROM findings WHERE s=?`, s); err != nil {
		return err
	}
	for _, f := range findings(evs, last) {
		if _, err := tx.Exec(`INSERT INTO findings(s,run,type,ts,obj,detail) VALUES(?,?,?,?,?,?)`,
			s, f.run, f.typ, f.ts, f.obj, f.detail); err != nil {
			return err
		}
	}
	return tx.Commit()
}

// analyzeSolo covers what happened outside any session.
func (a *App) analyzeSolo(run string) error {
	a.analyzeMu.Lock()
	defer a.analyzeMu.Unlock()
	evs, err := a.events(`s='' AND run=?`, run)
	if err != nil {
		return err
	}
	tx, err := a.db.Begin()
	if err != nil {
		return err
	}
	defer tx.Rollback()
	if _, err := tx.Exec(`DELETE FROM findings WHERE s='' AND run=?`, run); err != nil {
		return err
	}
	for _, f := range findings(evs, nil) {
		if _, err := tx.Exec(`INSERT INTO findings(s,run,type,ts,obj,detail) VALUES('',?,?,?,?,?)`,
			run, f.typ, f.ts, f.obj, f.detail); err != nil {
			return err
		}
	}
	return tx.Commit()
}
