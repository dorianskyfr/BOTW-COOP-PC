// gen writes synthetic journals and, with -url, sends them to a server.
//
//	go run ./cmd/gen -players 3 -out demo
//	go run ./cmd/gen -url http://127.0.0.1:8787
package main

import (
	"flag"
	"fmt"
	"io"
	"log"
	"net/http"
	"os"
	"path/filepath"
	"strings"
	"time"

	"diagd/internal/synth"
)

func main() {
	players := flag.Int("players", 2, "2 or 3 (the third never sends its journal)")
	out := flag.String("out", "", "folder to write the journals to")
	url := flag.String("url", "", "server to send them to")
	seed := flag.String("seed", "demo", "changes the identifiers")
	key := flag.String("key", os.Getenv("DIAG_INGEST_KEY"), "ingest key")
	flag.Parse()
	if *players < 2 || *players > 3 || (*out == "" && *url == "") {
		log.Fatal("give -players 2 or 3 and -out and/or -url")
	}
	start := time.Now().Add(-time.Hour).UnixMilli()
	for _, r := range synth.Story(*players, start, *seed) {
		for _, part := range r.Names() {
			lines := r.Parts()[part]
			if *out != "" {
				ext := map[string]string{"events": ".jsonl", "log": ".log"}[part]
				if err := os.MkdirAll(*out, 0o755); err != nil {
					log.Fatal(err)
				}
				if err := os.WriteFile(filepath.Join(*out, r.Run+ext), []byte(strings.Join(lines, "\n")+"\n"), 0o644); err != nil {
					log.Fatal(err)
				}
			}
			if *url != "" {
				req, err := synth.Request(strings.TrimRight(*url, "/"), r, part, lines, *key)
				if err != nil {
					log.Fatal(err)
				}
				res, err := http.DefaultClient.Do(req)
				if err != nil {
					log.Fatal(err)
				}
				msg, _ := io.ReadAll(res.Body)
				res.Body.Close()
				fmt.Printf("%s %s: %d %s", r.Run, part, res.StatusCode, msg)
			}
		}
	}
}
