package main

import (
	"encoding/json"
	"net/http/httptest"
	"os"
	"testing"
	"time"
)

func TestAudience(t *testing.T) {
	path := t.TempDir() + "/stats.json"
	a, err := loadAudience(path)
	if err != nil {
		t.Fatal(err)
	}
	stats = a
	defer func() { stats = nil }()
	for i, ip := range []string{"192.0.2.10", "::ffff:192.0.2.10", "192.0.2.11"} {
		req := httptest.NewRequest("HEAD", "/stable/mk11.ota", nil)
		req.Header.Set("X-OTA-IP", ip)
		serve(httptest.NewRecorder(), req)
		if err = a.save(); err != nil {
			t.Fatal(err)
		}
		b, _ := os.ReadFile(path)
		var rows []daily
		if json.Unmarshal(b, &rows) != nil || len(rows) != 1 || rows[0] != (daily{a.day, uint64(1 + i/2), uint64(i + 1), 0}) {
			t.Fatal("counts")
		}
		expected, _ := json.Marshal(rows)
		if string(b) != string(expected) {
			t.Fatal("unexpected fields")
		}
		t.Logf("requests=%d unique=%d", i+1, rows[0].Unique)
	}
	a.downloaded(a.day)
	if a.save() != nil {
		t.Fatal("save")
	}
	next, err := loadAudience(path)
	if err != nil || next.salt == a.salt || *next.rows[a.day] != (daily{a.day, 2, 3, 1}) {
		t.Fatal("restart")
	}
	salt := a.salt
	a.rotate(time.Now().Add(24 * time.Hour))
	if salt == a.salt || len(a.seen) != 0 || a.rows[a.day].Unique != 0 {
		t.Fatal("rotation")
	}
	if os.Remove(path) != nil {
		t.Fatal("cleanup")
	}
}
