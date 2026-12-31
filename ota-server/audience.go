package main

import (
	"crypto/rand"
	"crypto/sha256"
	"encoding/json"
	"os"
	"sync"
	"time"
)

type daily struct {
	Date      string `json:"date"`
	Unique    uint64 `json:"unique_clients"`
	Requests  uint64 `json:"total_requests"`
	Downloads uint64 `json:"successful_downloads"`
}

type audience struct {
	sync.Mutex
	path, day string
	salt      [32]byte
	seen      map[[32]byte]struct{}
	rows      map[string]*daily
	dirty     bool
}

var stats *audience

func loadAudience(path string) (*audience, error) {
	a := &audience{path: path, rows: make(map[string]*daily)}
	data, err := os.ReadFile(path)
	if err == nil {
		var rows []daily
		if err = json.Unmarshal(data, &rows); err != nil {
			return nil, err
		}
		for i := range rows {
			if _, err = time.Parse(time.DateOnly, rows[i].Date); err != nil {
				return nil, err
			}
			a.rows[rows[i].Date] = &rows[i]
		}
	} else if !os.IsNotExist(err) {
		return nil, err
	}
	a.rotate(time.Now())
	return a, a.save()
}

// Caller holds the lock after initialization. Never persist the salt or seen set.
func (a *audience) rotate(now time.Time) {
	day := now.UTC().Format(time.DateOnly)
	if day == a.day {
		return
	}
	a.day = day
	rand.Read(a.salt[:])
	a.seen = make(map[[32]byte]struct{})
	if a.rows[day] == nil {
		a.rows[day] = &daily{Date: day}
		a.dirty = true
	}
}

func (a *audience) request(ip string) string {
	a.Lock()
	defer a.Unlock()
	a.rotate(time.Now())
	d := a.rows[a.day]
	d.Requests++
	key := sha256.Sum256(append([]byte(ip+a.day), a.salt[:]...))
	if _, ok := a.seen[key]; !ok {
		a.seen[key] = struct{}{}
		d.Unique++
	}
	a.dirty = true
	return a.day
}

func (a *audience) downloaded(day string) {
	a.Lock()
	defer a.Unlock()
	a.rows[day].Downloads++
	a.dirty = true
}

// Coalesce writes under load. Attribute a completed stream to its start date.
func (a *audience) save() error {
	a.Lock()
	defer a.Unlock()
	a.rotate(time.Now())
	if !a.dirty {
		return nil
	}
	rows := make([]daily, 0, len(a.rows))
	for _, d := range a.rows {
		rows = append(rows, *d)
	}
	data, err := json.Marshal(rows)
	if err != nil {
		return err
	}
	tmp := a.path + ".tmp"
	if err = os.WriteFile(tmp, data, 0600); err != nil {
		return err
	}
	if err = os.Rename(tmp, a.path); err != nil {
		return err
	}
	a.dirty = false
	return nil
}
