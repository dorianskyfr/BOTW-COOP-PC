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
