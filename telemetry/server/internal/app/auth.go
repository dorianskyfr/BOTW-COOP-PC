package app

import (
	"crypto/rand"
	"crypto/subtle"
	"encoding/hex"
	"net/http"
	"sync"
	"time"

	"golang.org/x/crypto/bcrypt"
)

const (
	sessionLife  = 12 * time.Hour
	failWindow   = 15 * time.Minute
	failPerIP    = 5
	failGlobal   = 100
	cookieName   = "diag_sid"
	preCookie    = "diag_pre"
	maxLoginBody = 4 << 10
)

type login struct {
	csrf    string
	expires time.Time
}

type auth struct {
	hash     []byte
	mu       sync.Mutex
	sessions map[string]login
	fails    map[string][]time.Time // by IP, memory only
	all      []time.Time
	slots    chan struct{} // bcrypt is deliberately slow: bound it
}

func newAuth(hash string) *auth {
	return &auth{hash: []byte(hash), sessions: map[string]login{}, fails: map[string][]time.Time{}, slots: make(chan struct{}, 2)}
}

func token() string {
	b := make([]byte, 32)
	rand.Read(b) // never fails
	return hex.EncodeToString(b)
}

func same(a, b string) bool { return a != "" && subtle.ConstantTimeCompare([]byte(a), []byte(b)) == 1 }

func cookie(w http.ResponseWriter, name, value string, age int) {
	http.SetCookie(w, &http.Cookie{Name: name, Value: value, Path: "/", MaxAge: age,
		HttpOnly: true, Secure: true, SameSite: http.SameSiteStrictMode})
}

func recent(t []time.Time, now time.Time) []time.Time {
	for len(t) > 0 && now.Sub(t[0]) > failWindow {
		t = t[1:]
	}
	return t
}

// attempt books a login try; false when this address (or everyone) has failed too often.
func (x *auth) attempt(ip string, now time.Time) bool {
	x.mu.Lock()
	defer x.mu.Unlock()
	x.all = recent(x.all, now)
	if len(x.fails) > 1000 {
		for k, v := range x.fails {
			if len(recent(v, now)) == 0 {
				delete(x.fails, k)
			}
		}
	}
	x.fails[ip] = recent(x.fails[ip], now)
	if len(x.fails[ip]) >= failPerIP || len(x.all) >= failGlobal {
		return false
	}
	// Counted before checking, so parallel guesses cannot slip through.
	x.fails[ip] = append(x.fails[ip], now)
	x.all = append(x.all, now)
	return true
}

func (x *auth) succeed(ip string, now time.Time) (string, login) {
	x.mu.Lock()
	defer x.mu.Unlock()
	delete(x.fails, ip)
	if len(x.all) > 0 {
		x.all = x.all[:len(x.all)-1]
	}
	for k, s := range x.sessions {
		if now.After(s.expires) {
			delete(x.sessions, k)
		}
	}
	id, s := token(), login{csrf: token(), expires: now.Add(sessionLife)}
	x.sessions[id] = s
	return id, s
}

func (a *App) session(r *http.Request) (string, login, bool) {
	c, err := r.Cookie(cookieName)
	if err != nil {
		return "", login{}, false
	}
	a.auth.mu.Lock()
	defer a.auth.mu.Unlock()
	s, ok := a.auth.sessions[c.Value]
	if !ok || a.now().After(s.expires) {
		return "", login{}, false
	}
	return c.Value, s, true
}

// private guards a dashboard page.
func (a *App) private(h func(http.ResponseWriter, *http.Request, login)) http.HandlerFunc {
	return func(w http.ResponseWriter, r *http.Request) {
		_, s, ok := a.session(r)
		if !ok {
			http.Redirect(w, r, "/login", http.StatusSeeOther)
			return
		}
		h(w, r, s)
	}
}

func (a *App) loginPage(w http.ResponseWriter, code int, msg string) {
	pre := token()
	cookie(w, preCookie, pre, 3600)
	a.render(w, code, "login", page{Title: "Connexion", Data: map[string]any{"Pre": pre, "Message": msg}})
}

func (a *App) loginGet(w http.ResponseWriter, r *http.Request) { a.loginPage(w, http.StatusOK, "") }

func (a *App) loginPost(w http.ResponseWriter, r *http.Request) {
	r.Body = http.MaxBytesReader(w, r.Body, maxLoginBody)
	c, err := r.Cookie(preCookie)
	if err != nil || !same(r.PostFormValue("csrf"), c.Value) {
		a.loginPage(w, http.StatusForbidden, "Formulaire expiré, recommencez.")
		return
	}
	if len(a.auth.hash) == 0 {
		a.loginPage(w, http.StatusForbidden, "Aucun mot de passe n'est configuré sur le serveur.")
		return
	}
	ip := a.clientIP(r)
	if !a.auth.attempt(ip, a.now()) {
		w.Header().Set("Retry-After", "900")
		a.loginPage(w, http.StatusTooManyRequests, "Trop d'essais. Réessayez dans 15 minutes.")
		return
	}
	a.auth.slots <- struct{}{}
	err = bcrypt.CompareHashAndPassword(a.auth.hash, []byte(r.PostFormValue("password")))
	<-a.auth.slots
	if err != nil {
		a.loginPage(w, http.StatusUnauthorized, "Mot de passe incorrect.")
		return
	}
	id, _ := a.auth.succeed(ip, a.now())
	cookie(w, preCookie, "", -1)
	cookie(w, cookieName, id, int(sessionLife/time.Second))
	http.Redirect(w, r, "/", http.StatusSeeOther)
}

func (a *App) logout(w http.ResponseWriter, r *http.Request) {
	r.Body = http.MaxBytesReader(w, r.Body, maxLoginBody)
	id, s, ok := a.session(r)
	if !ok || !same(r.PostFormValue("csrf"), s.csrf) {
		http.Error(w, "forbidden", http.StatusForbidden)
		return
	}
	a.auth.mu.Lock()
	delete(a.auth.sessions, id)
	a.auth.mu.Unlock()
	cookie(w, cookieName, "", -1)
	http.Redirect(w, r, "/login", http.StatusSeeOther)
}
