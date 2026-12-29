package app

import (
	"context"
	"testing"
	"time"

	"diagd/internal/synth"
)

// go test -run XXX -bench Ingest -benchtime 1x ./internal/app
func BenchmarkIngest(b *testing.B) {
	c := Default()
	c.DataDir = b.TempDir()
	a, err := New(c)
	if err != nil {
		b.Fatal(err)
	}
	defer a.Close()
	j := synth.New("bench", 0, time.Now().UnixMilli(), 0)
	j.Session = synth.ID("bench", 16)
	for i := range 100_000 {
		j.Ev(int64(i)*20, "net", "debug", synth.M{"p": 1, "rtt": 48, "jit": 4, "loss": 0.5, "tx": 300, "rx": 298, "path": "direct"})
	}
	bytes := 0
	for _, l := range j.Lines {
		bytes += len(l) + 1
	}
	b.SetBytes(int64(bytes))
	b.ResetTimer()
	for range b.N {
		req, _ := synth.Request("http://x", j.Run, "events", j.Lines, "")
		start := time.Now()
		if code := serve(a, req).Code; code != 201 {
			b.Fatal(code)
		}
		mid := time.Now()
		a.IndexPending(context.Background())
		b.ReportMetric(mid.Sub(start).Seconds(), "ingest-s")
		b.ReportMetric(time.Since(mid).Seconds(), "index-s")
	}
}
