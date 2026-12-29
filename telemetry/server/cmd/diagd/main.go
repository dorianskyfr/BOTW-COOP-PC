// diagd receives the mod's journals and shows them to the developer.
//
//	diagd                 serve
//	diagd hash-password   read a password, print its bcrypt hash
//	diagd healthcheck     exit 0 when the local server answers
package main

import (
	"bufio"
	"context"
	"errors"
	"fmt"
	"io"
	"log"
	"net"
	"net/http"
	"os"
	"os/signal"
	"regexp"
	"strings"
	"syscall"
	"time"

	"golang.org/x/crypto/bcrypt"
	"golang.org/x/term"

	"diagd/internal/app"
)

func main() {
	cmd := "serve"
	if len(os.Args) > 1 {
		cmd = os.Args[1]
	}
	var err error
	switch cmd {
	case "serve":
		err = serve()
	case "hash-password":
		err = hashPassword()
	case "healthcheck":
		err = healthcheck()
	default:
		err = fmt.Errorf("unknown command %q (serve, hash-password, healthcheck)", cmd)
	}
	if err != nil {
		fmt.Fprintln(os.Stderr, "diagd:", err)
		os.Exit(1)
	}
}

// net/http puts client addresses in its own messages; we never log them.
type noAddr struct{ w io.Writer }

var reAddr = regexp.MustCompile(`\[[0-9a-fA-F:.%\w]+\]:\d+|\b\d{1,3}(?:\.\d{1,3}){3}(?::\d+)?`)

func (n noAddr) Write(p []byte) (int, error) {
	_, err := n.w.Write(reAddr.ReplaceAll(p, []byte("<addr>")))
	return len(p), err
}

func serve() error {
	cfg, err := app.FromEnv()
	if err != nil {
		return err
	}
	a, err := app.New(cfg)
	if err != nil {
		return err
	}
	defer a.Close()
	if cfg.PasswordHash == "" {
		log.Print("no password hash configured: the dashboard stays closed")
	} else if _, err := bcrypt.Cost([]byte(cfg.PasswordHash)); err != nil {
		return errors.New("the password hash is not a bcrypt hash (see diagd hash-password)")
	}
	ctx, stop := signal.NotifyContext(context.Background(), os.Interrupt, syscall.SIGTERM)
	defer stop()
	workers := a.Start(ctx)
	srv := &http.Server{
		Addr: cfg.Addr, Handler: a.Handler(),
		ReadHeaderTimeout: 10 * time.Second, ReadTimeout: 5 * time.Minute, WriteTimeout: 10 * time.Minute,
		IdleTimeout: time.Minute, MaxHeaderBytes: 16 << 10,
		ErrorLog: log.New(noAddr{os.Stderr}, "", log.LstdFlags),
	}
	go func() {
		<-ctx.Done()
		c, cancel := context.WithTimeout(context.Background(), 20*time.Second)
		defer cancel()
		srv.Shutdown(c)
	}()
	l, err := net.Listen("tcp", cfg.Addr)
	if err != nil {
		return err
	}
	log.Printf("listening on %s, retention %d days", cfg.Addr, cfg.RetentionDays)
	err = srv.Serve(l)
	stop()
	workers.Wait()
	if errors.Is(err, http.ErrServerClosed) {
		return nil
	}
	return err
}

func hashPassword() error {
	var pw string
	if fd := int(os.Stdin.Fd()); term.IsTerminal(fd) {
		fmt.Fprint(os.Stderr, "Mot de passe (12 caractères au moins) : ")
		b, err := term.ReadPassword(fd)
		fmt.Fprintln(os.Stderr)
		if err != nil {
			return err
		}
		pw = string(b)
	} else {
		s, err := bufio.NewReader(os.Stdin).ReadString('\n')
		if err != nil && err != io.EOF {
			return err
		}
		pw = strings.TrimRight(strings.TrimPrefix(s, "\ufeff"), "\r\n")
	}
	if len(pw) < 12 {
		return errors.New("password shorter than 12 characters")
	}
	h, err := bcrypt.GenerateFromPassword([]byte(pw), 12)
	if err != nil {
		return err
	}
	fmt.Println(string(h))
	return nil
}

func healthcheck() error {
	cfg, err := app.FromEnv()
	if err != nil {
		return err
	}
	_, port, err := net.SplitHostPort(cfg.Addr)
	if err != nil {
		return err
	}
	c := &http.Client{Timeout: 5 * time.Second}
	r, err := c.Get("http://" + net.JoinHostPort("127.0.0.1", port) + "/v1/health")
	if err != nil {
		return err
	}
	defer r.Body.Close()
	if r.StatusCode != http.StatusOK {
		return fmt.Errorf("health: %s", r.Status)
	}
	return nil
}
