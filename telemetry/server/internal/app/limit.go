package app

import (
	"sync"
	"time"
)

// limiter is a token bucket per key, in memory only.
type limiter struct {
	mu      sync.Mutex
	perMin  float64
	buckets map[string]*bucket
}

type bucket struct {
	tokens float64
	at     time.Time
}

func newLimiter(perMin int) *limiter {
	return &limiter{perMin: float64(perMin), buckets: map[string]*bucket{}}
}

// allow takes one token, or says how long to wait.
func (l *limiter) allow(key string, now time.Time) (bool, time.Duration) {
	l.mu.Lock()
	defer l.mu.Unlock()
	burst := max(l.perMin/2, 1)
	if len(l.buckets) > 10000 {
		for k, b := range l.buckets {
			if now.Sub(b.at) > 2*time.Minute {
				delete(l.buckets, k)
			}
		}
		if len(l.buckets) > 10000 { // a flood of keys: refuse new ones
			if _, ok := l.buckets[key]; !ok {
				return false, time.Minute
			}
		}
	}
	b := l.buckets[key]
	if b == nil {
		b = &bucket{tokens: burst, at: now}
		l.buckets[key] = b
	}
	b.tokens = min(burst, b.tokens+now.Sub(b.at).Minutes()*l.perMin)
	b.at = now
	if b.tokens < 1 {
		return false, time.Duration((1 - b.tokens) / l.perMin * float64(time.Minute))
	}
	b.tokens--
	return true, 0
}

// One slow sender must not keep the others out.
const (
	maxReceivingIP = 16
	maxReceiving   = 64
	maxReceive     = 2 * time.Minute
)

// inFlight counts the uploads being received, in all and for each address.
type inFlight struct {
	mu  sync.Mutex
	all int
	by  map[string]int
}

func (f *inFlight) enter(key string, most int) bool {
	f.mu.Lock()
	defer f.mu.Unlock()
	if f.all >= maxReceiving || f.by[key] >= most {
		return false
	}
	if f.by == nil {
		f.by = map[string]int{}
	}
	f.all++
	f.by[key]++
	return true
}

func (f *inFlight) leave(key string) {
	f.mu.Lock()
	defer f.mu.Unlock()
	f.all--
	if f.by[key]--; f.by[key] <= 0 {
		delete(f.by, key)
	}
}
