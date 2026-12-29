package app

import (
	"bytes"
	"encoding/json"
	"net/netip"
	"regexp"
	"strings"
)

// A second line of defence: the game and the launcher already leave these out.
var (
	reIPv4  = regexp.MustCompile(`\b(?:(?:25[0-5]|2[0-4]\d|1?\d?\d)\.){3}(?:25[0-5]|2[0-4]\d|1?\d?\d)\b`)
	reIPv6  = regexp.MustCompile(`[0-9A-Fa-f]{0,4}:[0-9A-Fa-f:.]*:[0-9A-Fa-f.]*(?:%[\w.]+)?`)
	reEmail = regexp.MustCompile(`[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[A-Za-z]{2,}`)
	reHome  = regexp.MustCompile(`(?i)([a-z]:[\\/]+(?:users|documents and settings)[\\/]+|/(?:home|users)/)([^\\/:"'<>|\r\n]+)`)
	reJWT   = regexp.MustCompile(`\beyJ[\w-]+\.[\w-]+\.[\w-]+`)
	rePref  = regexp.MustCompile(`\b(?:sk-|ghp_|gho_|github_pat_|xox[abp]-)[\w-]{10,}`)
	// keyword, then : = or "is", then the value
	reSecret = regexp.MustCompile(`(?i)((?:token|password|passwd|pwd|secret|api[_-]?key|authorization|(?:room|join|invite)[ _-]?code|code[ _-]?salon)["']?(?:\s*[:=]\s*|\s+is\s+|\s+)["']?(?:bearer\s+)?)([^\s"',;]{4,})`)
	reBearer = regexp.MustCompile(`(?i)(bearer\s+)([\w.+/=-]{8,})`)
	reLong   = regexp.MustCompile(`[A-Za-z0-9+=]{32,}`) // no "/": game paths stay readable
	// the places where the game's log names a player
	reNamed = regexp.MustCompile(`(\bis called ")(?:.*)(")|(\bplayer \d+ \()(?:.*)(\) (?:has|is|plays|was|left|joined|as)\b)`)
	// the mod's room codes: 8 characters of base32 (kept only when letters and digits are mixed)
	reRoom = regexp.MustCompile(`\b[A-Z2-7]{8}\b`)
)

// mask hides addresses, e-mails and user folders; free text also loses anything that looks like a secret.
func mask(s string, free bool) string {
	if strings.IndexByte(s, '.') >= 0 {
		s = reIPv4.ReplaceAllString(s, "<ip>")
	}
	if strings.Count(s, ":") >= 2 {
		s = maskIPv6(s)
	}
	if strings.IndexByte(s, '@') >= 0 {
		s = reEmail.ReplaceAllString(s, "<email>")
	}
	if strings.ContainsAny(s, `/\`) {
		s = reHome.ReplaceAllString(s, "${1}<user>")
	}
	if !free || len(s) < 8 {
		return s
	}
	s = reNamed.ReplaceAllString(s, "${1}${3}<name>${2}${4}")
	s = reJWT.ReplaceAllString(s, "<token>")
	s = rePref.ReplaceAllString(s, "<token>")
	s = reBearer.ReplaceAllString(s, "${1}<token>")
	s = reSecret.ReplaceAllStringFunc(s, func(m string) string {
		g := reSecret.FindStringSubmatch(m)
		// "join code set": a plain lowercase word is not a secret unless introduced by : or =
		if !strings.ContainsAny(g[1], ":=") && strings.Trim(g[2], "abcdefghijklmnopqrstuvwxyz.()") == "" {
			return m
		}
		return g[1] + "<secret>"
	})
	s = reLong.ReplaceAllStringFunc(s, func(m string) string {
		if strings.ContainsAny(m, "0123456789") {
			return "<token>"
		}
		return m
	})
	return reRoom.ReplaceAllStringFunc(s, func(m string) string {
		if strings.ContainsAny(m, "234567") && strings.Trim(m, "234567") != "" {
			return "<code>"
		}
		return m
	})
}

func maskIPv6(s string) string {
	loc := reIPv6.FindAllStringIndex(s, -1)
	if loc == nil {
		return s
	}
	word := func(i int) bool {
		if i < 0 || i >= len(s) {
			return false
		}
		c := s[i]
		return c == '_' || c >= '0' && c <= '9' || c >= 'a' && c <= 'z' || c >= 'A' && c <= 'Z'
	}
	var b strings.Builder
	last := 0
	for _, l := range loc {
		m := strings.TrimRight(s[l[0]:l[1]], ".")
		if strings.HasSuffix(m, ":") && !strings.HasSuffix(m, "::") {
			m = m[:len(m)-1]
		}
		end := l[0] + len(m)
		ip, err := netip.ParseAddr(m)
		// "std::vector" also parses: ignore matches glued to a word
		if err != nil || !ip.Is6() || len(m) < 3 || word(l[0]-1) || word(end) {
			continue
		}
		b.WriteString(s[last:l[0]])
		b.WriteString("<ip>")
		last = end
	}
	b.WriteString(s[last:])
	return b.String()
}

// Keys with identifiers or fixed words: token patterns would damage them.
var structured = map[string]bool{"run": true, "player": true, "s": true, "tx": true, "id": true, "obj": true,
	"k": true, "lv": true, "op": true, "src": true, "mod": true, "os": true, "level": true, "mode": true, "path": true}

// scrubLine cleans one journal line; a damaged line is treated as free text.
func scrubLine(line []byte) []byte {
	dec := json.NewDecoder(bytes.NewReader(line))
	dec.UseNumber()
	var m map[string]any
	if dec.Decode(&m) != nil || len(bytes.TrimSpace(line[dec.InputOffset():])) != 0 {
		return []byte(mask(string(line), true))
	}
	v, changed := scrubValue(m, true)
	if !changed {
		return line
	}
	var b bytes.Buffer
	enc := json.NewEncoder(&b)
	enc.SetEscapeHTML(false)
	if enc.Encode(v) != nil {
		return []byte(mask(string(line), true))
	}
	return bytes.TrimRight(b.Bytes(), "\n")
}

func scrubValue(v any, free bool) (any, bool) {
	changed := false
	switch t := v.(type) {
	case string:
		s := mask(t, free)
		return s, s != t
	case []any:
		for i := range t {
			n, c := scrubValue(t[i], free)
			t[i], changed = n, changed || c
		}
	case map[string]any:
		out := make(map[string]any, len(t))
		for k, x := range t {
			n, c := scrubValue(x, free && !structured[k])
			nk := mask(k, false)
			out[nk] = n
			changed = changed || c || nk != k
		}
		return out, changed
	}
	return v, changed
}
