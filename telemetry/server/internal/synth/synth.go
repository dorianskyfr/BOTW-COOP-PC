// Package synth builds made-up journals for tests and demos. Nothing here comes from a real game.
package synth

import (
	"bytes"
	"compress/gzip"
	"crypto/sha256"
	"encoding/hex"
	"encoding/json"
	"fmt"
	"io"
	"net/http"
	"sort"
)

type Run struct {
	Run, Player string
	Final       bool
	Lines       []string // the journal, head first
	Log         []string // the text log
}

// ID makes a stable hex identifier of n characters.
func ID(seed string, n int) string {
	h := sha256.Sum256([]byte(seed))
	return hex.EncodeToString(h[:])[:n]
}

// Journal writes a run's events in order.
type Journal struct {
	Run
	Session string
	Me      int
	Skew    int64 // ms this PC's clock is off
	start   int64
	n       int
}

func New(seed string, me int, start, skew int64) *Journal {
	j := &Journal{Run: Run{Run: ID("run"+seed, 32), Player: ID("player"+seed, 16), Final: true}, Me: me, Skew: skew, start: start}
	j.add(map[string]any{"k": "head", "v": 1, "ts": start + skew, "run": j.Run.Run, "player": j.Player,
		"mod": "1.0.0-rc.3", "proto": 247, "os": "windows", "level": "normal"})
	return j
}

func (j *Journal) add(m map[string]any) {
	b, _ := json.Marshal(m)
	j.Lines = append(j.Lines, string(b))
}

// Ev logs an event at true time t (ms after the start of the story).
func (j *Journal) Ev(t int64, k, lv string, kv map[string]any) {
	j.n++
	m := map[string]any{"ts": j.start + t + j.Skew, "up": t + 1000, "n": j.n, "k": k, "lv": lv, "me": j.Me}
	if j.Session != "" {
		m["s"] = j.Session
	}
	for key, v := range kv {
		m[key] = v
	}
	j.add(m)
}

// Skip loses count lines: a hole in n.
func (j *Journal) Skip(count int) { j.n += count }

type M = map[string]any

// Story is a session of 2 or 3 players: the host, a guest whose clock is 42 s ahead and who crashes,
// and, with three players, one whose journal never arrives. It holds a bug mark, packet loss, a lost
// line, duplicated rewards and items, and an authority conflict.
func Story(players int, start int64, seed string) []Run {
	s := ID("session"+seed, 16)
	host := New(seed+"host", 0, start, 0)
	guest := New(seed+"guest", 1, start, 42_000)
	third := ID("player"+seed+"third", 16)
	host.Session, guest.Session = s, s
	join := func(j *Journal, t int64, isHost bool) {
		j.Ev(t, "session.join", "info", M{"host": isHost, "players": players, "mode": "classic", "sharedbag": true, "expert": false})
	}
	join(host, 1000, true)
	join(guest, 5000, false)
	host.Ev(5100, "player.join", "info", M{"p": 1, "player": guest.Player})
	if players > 2 {
		host.Ev(9000, "player.join", "info", M{"p": 2, "player": third})
		guest.Ev(9000, "player.join", "info", M{"p": 2, "player": third})
	}
	for t := int64(10_000); t <= 290_000; t += 10_000 {
		loss := 0.5
		if t > 100_000 && t < 140_000 {
			loss = 12
		}
		host.Ev(t, "net", "debug", M{"p": 1, "rtt": 48, "jit": 4, "loss": loss, "tx": 300, "rx": 298, "path": "direct"})
		guest.Ev(t, "net", "debug", M{"p": 0, "rtt": 51, "jit": 5, "loss": loss, "tx": 298, "rx": 300, "path": "direct"})
		host.Ev(t+50, "perf", "debug", M{"fps": 59.5, "ms_max": 22, "cpu": 35, "mem": 3100, "gpu": 50})
		guest.Ev(t+50, "perf", "debug", M{"fps": 44, "ms_max": 80, "cpu": 71, "mem": 3400, "gpu": 90})
	}
	// Authority: the host gives the crate away, the guest never hears it was taken back.
	host.Ev(20_000, "authority", "info", M{"obj": "0x1a2b", "name": "Obj_BoxWood", "from": 0, "to": 1, "why": "grab"})
	guest.Ev(20_040, "authority", "info", M{"obj": "0x1a2b", "name": "Obj_BoxWood", "from": 0, "to": 1, "why": "grab"})
	host.Ev(40_000, "authority", "info", M{"obj": "0x1a2b", "name": "Obj_BoxWood", "from": 1, "to": 0, "why": "release"})
	host.Ev(60_000, "reward", "info", M{"op": "give", "src": "chest", "item": "Item_Ore_A", "count": 1, "tx": "r-1"})
	host.Ev(60_500, "reward", "warn", M{"op": "give", "src": "chest", "item": "Item_Ore_A", "count": 1, "tx": "r-1"})
	guest.Ev(61_000, "reward", "error", M{"op": "lost", "src": "chest", "item": "Item_Ore_A", "count": 1, "tx": "r-1"})
	guest.Ev(70_000, "item", "info", M{"op": "add", "item": "Item_Fruit_A", "count": 1, "src": "gift", "tx": "g-7"})
	guest.Ev(70_200, "item", "info", M{"op": "add", "item": "Item_Fruit_A", "count": 1, "src": "gift", "tx": "g-7"})
	host.Ev(80_000, "physfix", "info", M{"obj": "0x33", "name": "Obj_Boulder", "d": 1.4, "why": "rollback"})
	guest.Ev(90_000, "desync", "warn", M{"what": "position", "obj": "0x33", "name": "Obj_Boulder", "d": 3.2, "detail": "drift"})
	host.Skip(3) // lines lost on the host
	host.Ev(120_000, "log", "error", M{"msg": "[coop] player 1 is 120 events behind"})
	guest.Ev(121_000, "log", "error", M{"msg": "[coop] player 0 is 37 events behind"})
	guest.Ev(150_000, "bug", "warn", M{"id": "0badcafe", "region": "Plateau", "x": 10.5, "y": 3, "z": -20,
		"near": []M{{"name": "Obj_Boulder", "obj": "0x33", "d": 2}}, "text": "le rocher traverse le sol"})
	host.Ev(200_000, "death", "info", M{"p": 0, "cause": "fall", "ms": 0})
	host.Ev(205_000, "respawn", "info", M{"p": 0, "ms": 5000})
	guest.Ev(260_000, "log", "error", M{"msg": "access violation at 0x7ff612340000"})
	// The guest crashes here: no end line.
	host.Ev(265_000, "player.leave", "warn", M{"p": 1, "player": guest.Player, "reason": "lost"})
	host.Ev(300_000, "session.leave", "info", M{"reason": "quit", "dur": 299})
	host.Session = ""
	host.Ev(301_000, "end", "info", M{"reason": "quit"})
	host.Log = []string{"[coop] session started", "[coop] guest connected"}
	guest.Log = []string{"[coop] joined", "[crash] access violation"}
	return []Run{host.Run, guest.Run}
}

// Body is the gzip of the lines and its hex sha-256.
func Body(lines []string) (gz []byte, sha string) {
	var b bytes.Buffer
	w := gzip.NewWriter(&b)
	for _, l := range lines {
		io.WriteString(w, l+"\n")
	}
	w.Close()
	h := sha256.Sum256(b.Bytes())
	return b.Bytes(), hex.EncodeToString(h[:])
}

// Request builds the upload of one part, as the launcher does.
func Request(base string, r Run, part string, lines []string, key string) (*http.Request, error) {
	gz, sha := Body(lines)
	req, err := http.NewRequest("POST", fmt.Sprintf("%s/v1/reports/%s/%s", base, r.Run, part), bytes.NewReader(gz))
	if err != nil {
		return nil, err
	}
	final, reason := "0", "interval"
	if r.Final {
		final, reason = "1", "quit"
	}
	for k, v := range map[string]string{"Content-Type": "application/gzip", "X-Report-Sha256": sha, "X-Report-Player": r.Player,
		"X-Report-Final": final, "X-Report-Reason": reason, "X-Report-Delete-Hash": DeleteHash(r.Run)} {
		req.Header.Set(k, v)
	}
	if key != "" {
		req.Header.Set("X-Report-Key", key)
	}
	return req, nil
}

// DeleteValue is the synthetic run's delete value; DeleteHash what is sent with its reports.
func DeleteValue(run string) string { return ID("delete"+run, 64) }

func DeleteHash(run string) string {
	h := sha256.Sum256([]byte(DeleteValue(run)))
	return hex.EncodeToString(h[:])
}

// Parts lists a run's parts in sending order.
func (r Run) Parts() map[string][]string {
	p := map[string][]string{"events": r.Lines}
	if len(r.Log) > 0 {
		p["log"] = r.Log
	}
	return p
}

// Names returns the part names, events first.
func (r Run) Names() []string {
	var n []string
	for k := range r.Parts() {
		n = append(n, k)
	}
	sort.Strings(n)
	return n
}
