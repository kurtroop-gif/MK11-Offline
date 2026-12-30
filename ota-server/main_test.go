package main

import (
	"bytes"
	"context"
	"net/http/httptest"
	"testing"
	"time"
)

func TestLimits(t *testing.T) {
	now := time.Now()
	for i := 0; i < 10; i++ {
		c := allow("a", now)
		if c == nil {
			t.Fatal(i)
		}
		c.active--
	}
	for i := 0; i < 20; i++ {
		if allow("a", now) != nil {
			t.Fatal("rate")
		}
	}
	if allow("a", now.Add(59*time.Minute)) != nil {
		t.Fatal("ban")
	}
	now = now.Add(time.Hour)
	for i := 0; i < 3; i++ {
		if allow("a", now) == nil {
			t.Fatal("parallel")
		}
	}
	for i := 0; i < 20; i++ {
		if allow("a", now) != nil {
			t.Fatal("parallel limit")
		}
	}
	if clients["a"].until.Sub(now) != 24*time.Hour || allow("b", now) == nil {
		t.Fatal("repeat or isolation")
	}
}
func TestStream(t *testing.T) {
	data := bytes.Repeat([]byte("a"), 32769)
	var out bytes.Buffer
	start := time.Now()
	if stream(context.Background(), &out, bytes.NewReader(data), int64(len(data))) != nil || !bytes.Equal(data, out.Bytes()) || time.Since(start) < time.Second/16 {
		t.Fatal("transfer")
	}
	ctx, cancel := context.WithCancel(context.Background())
	cancel()
	if stream(ctx, &out, bytes.NewReader(data), int64(len(data))) != context.Canceled {
		t.Fatal("cancel")
	}
}
func TestCapacity(t *testing.T) {
	for i := 0; i < cap(streams); i++ {
		streams <- struct{}{}
	}
	defer func() {
		for len(streams) > 0 {
			<-streams
		}
	}()
	req := httptest.NewRequest("GET", "/stable/mk11.ota", nil)
	req.Header.Set("X-OTA-IP", "192.0.2.3")
	w := httptest.NewRecorder()
	serve(w, req)
	if w.Code != 503 {
		t.Fatal(w.Code)
	}
}
