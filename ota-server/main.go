// Loopback only. Caddy overwrites X-OTA-IP with the TCP peer address.
package main

import (
	"context"
	"io"
	"log"
	"net/http"
	"net/netip"
	"os"
	"os/signal"
	"strconv"
	"sync"
	"sync/atomic"
	"syscall"
	"time"
)

type client struct {
	hits                          [10]time.Time
	next, active, excess          int
	last, window, until, previous time.Time
}

var mu sync.Mutex
var clients = map[string]*client{}

func allow(ip string, now time.Time) *client {
	mu.Lock()
	defer mu.Unlock()
	c := clients[ip]
	if c == nil {
		if len(clients) >= 65536 {
			return nil
		}
		c = &client{}
		clients[ip] = c
	}
	c.last = now
	if now.Before(c.until) {
		return nil
	}
	if c.active >= 3 || now.Sub(c.hits[c.next]) < time.Minute {
		if now.Sub(c.window) >= time.Minute {
			c.window = now
			c.excess = 0
		}
		c.excess++
		if c.excess == 1 {
			log.Print("rate limit")
		}
		if c.excess >= 20 {
			period := time.Hour
			if now.Sub(c.previous) < 48*time.Hour {
				period = 24 * time.Hour
			}
			c.previous = now
			c.until = now.Add(period)
			log.Printf("OTA ban %s", period)
		}
		return nil
	}
	c.hits[c.next] = now
	c.next = (c.next + 1) % len(c.hits)
	c.active++
	return c
}

// Cap payload throughput at 12 streams x 512 KiB/s, with one initial chunk per stream.
var streams = make(chan struct{}, 12)
var requests, denied, busy, sent, failed atomic.Uint64

func stream(ctx context.Context, w io.Writer, src io.Reader, size int64) error {
	buf := make([]byte, 16*1024)
	for size > 0 {
		n := min(size, int64(len(buf)))
		if _, err := io.ReadFull(src, buf[:n]); err != nil {
			return err
		}
		written, err := w.Write(buf[:n])
		sent.Add(uint64(written))
		if err != nil {
			return err
		}
		if int64(written) != n {
			return io.ErrShortWrite
		}
		size -= n
		if size > 0 {
			select {
			case <-ctx.Done():
				return ctx.Err()
			case <-time.After(time.Second / 32):
			}
		}
	}
	return nil
}
func serve(w http.ResponseWriter, r *http.Request) {
	requests.Add(1)
	ip, err := netip.ParseAddr(r.Header.Get("X-OTA-IP"))
	if err != nil {
		w.WriteHeader(403)
		return
	}
	c := allow(ip.Unmap().String(), time.Now())
	if c == nil {
		denied.Add(1)
		w.WriteHeader(429)
		return
	}
	defer func() { mu.Lock(); c.active--; mu.Unlock() }()
	if r.Method != "GET" && r.Method != "HEAD" {
		w.Header().Set("Allow", "GET, HEAD")
		w.WriteHeader(405)
		return
	}
	switch r.URL.Path {
	case "/health", "/stable/mk11.ota":
	default:
		w.WriteHeader(404)
		return
	}
	if r.ContentLength != 0 {
		w.WriteHeader(400)
		return
	}
	var day string
	if stats != nil && r.URL.Path == "/stable/mk11.ota" {
		day = stats.request(ip.Unmap().String())
	}
	if r.Method == "GET" && r.URL.Path == "/stable/mk11.ota" {
		select {
		case streams <- struct{}{}:
			defer func() { <-streams }()
		default:
			busy.Add(1)
			w.WriteHeader(503)
			return
		}
	}
	f, err := os.OpenInRoot("/srv/mk11-ota", r.URL.Path[1:])
	if err != nil {
		if os.IsNotExist(err) && r.URL.Path == "/stable/mk11.ota" {
			w.WriteHeader(204)
		} else {
			w.WriteHeader(503)
		}
		return
	}
	defer f.Close()
	st, err := f.Stat()
	if err != nil || !st.Mode().IsRegular() {
		w.WriteHeader(503)
		return
	}
	w.Header().Set("Content-Length", strconv.FormatInt(st.Size(), 10))
	typ := "application/octet-stream"
	if r.URL.Path == "/health" {
		typ = "text/plain"
	}
	w.Header().Set("Content-Type", typ)
	if r.Method == "GET" {
		if err := stream(r.Context(), w, f, st.Size()); err != nil {
			failed.Add(1)
			panic(http.ErrAbortHandler)
		}
		if day != "" && st.Size() > 0 {
			stats.downloaded(day)
		}
	}
}
func main() {
	var err error
	stats, err = loadAudience("/var/lib/ota-quota/stats.json")
	if err != nil {
		log.Fatal("cannot initialize audience counters")
	}
	flush := func() {
		if stats.save() != nil {
			log.Print("cannot save audience counters")
		}
	}
	go func() {
		for range time.Tick(time.Second) {
			flush()
		}
	}()

	go func() {
		for now := range time.Tick(time.Minute) {
			if n := requests.Swap(0); n > 0 || len(streams) > 0 || sent.Load() > 0 || failed.Load() > 0 {
				log.Printf("minute requests=%d rate_rejected=%d busy=%d interrupted=%d bytes=%d active=%d", n, denied.Swap(0), busy.Swap(0), failed.Swap(0), sent.Swap(0), len(streams))
			}
			mu.Lock()
			for k, c := range clients {
				if c.active == 0 && now.Sub(c.last) > 2*time.Minute && now.Sub(c.previous) > 48*time.Hour {
					delete(clients, k)
				}
			}
			mu.Unlock()
		}
	}()
	s := http.Server{ErrorLog: log.New(io.Discard, "", 0), Addr: "127.0.0.1:18144", Handler: http.HandlerFunc(serve), MaxHeaderBytes: 16384, ReadTimeout: 5 * time.Second, WriteTimeout: 90 * time.Second, IdleTimeout: 30 * time.Second}
	stop := make(chan os.Signal, 1)
	signal.Notify(stop, syscall.SIGTERM, os.Interrupt)
	go func() {
		if err := s.ListenAndServe(); err != http.ErrServerClosed {
			log.Fatal("OTA listener failed")
		}
	}()
	<-stop
	ctx, cancel := context.WithTimeout(context.Background(), 90*time.Second)
	defer cancel()
	s.Shutdown(ctx)
	flush()
}
