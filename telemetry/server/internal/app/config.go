package app

import (
	"fmt"
	"net/netip"
	"os"
	"strconv"
	"strings"
	"time"
)

// Config comes from the environment (see .env.example).
type Config struct {
	Addr, DataDir, IngestKey, PasswordHash, RelayDir string
	RetentionDays                                    int
	MaxDisk, MaxBody, MaxUnpacked                    int64
	TrustedProxy                                     []netip.Prefix
	RateIP, RatePlayer                               int // requests per minute
}

func Default() Config {
	return Config{
		Addr: "127.0.0.1:8787", DataDir: "data", RetentionDays: 30,
		MaxDisk: 5 << 30, MaxBody: 16 << 20, MaxUnpacked: 256 << 20,
		RateIP: 120, RatePlayer: 60,
	}
}

func FromEnv() (Config, error) {
	c := Default()
	str := func(k string, v *string) {
		if s := os.Getenv(k); s != "" {
			*v = s
		}
	}
	var err error
	num := func(k string, v *int) {
		if s := os.Getenv(k); s != "" {
			n, e := strconv.Atoi(s)
			if e != nil || n <= 0 {
				err = fmt.Errorf("%s: want a positive number", k)
				return
			}
			*v = n
		}
	}
	str("DIAG_ADDR", &c.Addr)
	str("DIAG_DATA", &c.DataDir)
	str("DIAG_INGEST_KEY", &c.IngestKey)
	str("DIAG_PASSWORD_HASH", &c.PasswordHash)
	str("DIAG_RELAY_LOGS", &c.RelayDir)
	num("DIAG_RETENTION_DAYS", &c.RetentionDays)
	mb := int(c.MaxDisk >> 20)
	num("DIAG_MAX_DISK_MB", &mb)
	c.MaxDisk = int64(mb) << 20
	num("DIAG_RATE_IP", &c.RateIP)
	num("DIAG_RATE_PLAYER", &c.RatePlayer)
	if f := os.Getenv("DIAG_PASSWORD_HASH_FILE"); f != "" && c.PasswordHash == "" {
		b, e := os.ReadFile(f)
		if e != nil {
			return c, fmt.Errorf("password hash file: %w", e)
		}
		c.PasswordHash = strings.TrimSpace(string(b))
	}
	for _, s := range strings.Split(os.Getenv("DIAG_TRUSTED_PROXY"), ",") {
		if s = strings.TrimSpace(s); s == "" {
			continue
		}
		p, e := netip.ParsePrefix(s)
		if e != nil {
			a, e2 := netip.ParseAddr(s)
			if e2 != nil {
				return c, fmt.Errorf("DIAG_TRUSTED_PROXY: bad address or prefix")
			}
			p = netip.PrefixFrom(a, a.BitLen())
		}
		c.TrustedProxy = append(c.TrustedProxy, p.Masked())
	}
	return c, err
}

func (c Config) retention() time.Duration { return time.Duration(c.RetentionDays) * 24 * time.Hour }
