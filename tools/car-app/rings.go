// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0

package main

// The roundabout base from OpenStreetMap (tools/osm-roundabouts, build.py). It is data, not a part of a build: it lies in
// the data folder, has its own date, and an older package or a rollback leaves it alone. nbt-aad reads it again when it
// changes, so nothing has to be restarted, and without it the HUD draws its usual icons.

import (
	"bytes"
	"encoding/binary"
	"fmt"
	"os"
	"path/filepath"
	"time"
)

const ringsName = "roundabouts.bin"

type Rings struct {
	Date int    `json:"date"` // of the map, YYYYMMDD
	N    int    `json:"n"`
	Hash string `json:"hash"`
	From string `json:"from"` // the folder it lies in
	data []byte
}

func (r *Rings) day() string {
	return fmt.Sprintf("%04d-%02d-%02d", r.Date/10000, r.Date/100%100, r.Date%100)
}

// parseRings accepts what RoundaboutDb::load in the car accepts, and wants a sensible date.
func parseRings(b []byte) (*Rings, error) {
	bad := func(why string) (*Rings, error) { return nil, msgf("Baza rond jest uszkodzona (%s).", why) }
	if len(b) < 16 || string(b[:4]) != "NRB1" {
		return bad("to nie ten format")
	}
	u := binary.LittleEndian.Uint32
	date, n, m := u(b[4:]), uint64(u(b[8:])), uint64(u(b[12:]))
	if _, err := time.Parse("20060102", fmt.Sprint(date)); err != nil {
		return bad("zła data")
	}
	if n == 0 || len(b) > 8<<20 || uint64(len(b)) != 16+16*n+8*m {
		return bad("zły rozmiar")
	}
	last := int32(-1 << 31)
	for i := uint64(0); i < n; i++ {
		r := b[16+16*i:]
		lat, first, arms := int32(u(r)), uint64(u(r[8:])), uint64(r[14])
		if lat < last || first+arms > m {
			return bad("zła zawartość")
		}
		last = lat
	}
	return &Rings{Date: int(date), N: int(n), Hash: hashOf(b), data: b}, nil
}

func loadRings(dir string) (*Rings, error) {
	st, err := os.Stat(filepath.Join(dir, ringsName))
	if err != nil {
		return nil, nil
	}
	if st.Size() > 8<<20 {
		return nil, msgf("Baza rond jest uszkodzona (%s).", "za duża")
	}
	b, err := os.ReadFile(filepath.Join(dir, ringsName))
	if err != nil {
		return nil, err
	}
	r, err := parseRings(b)
	if r != nil {
		r.From = filepath.Base(dir)
	}
	return r, err
}

// newestRings: the monthly update's file or a package's, whichever has the newer map.
func (a *App) newestRings() (*Rings, error) {
	best, err := loadRings(filepath.Join(a.Root, "osm-ronda"))
	for _, p := range a.packages() {
		if p.Rings != nil && (best == nil || p.Rings.Date > best.Date) {
			best = p.Rings
		}
	}
	if best != nil {
		err = nil
	}
	return best, err
}

func (p Paths) rings() string { return p.Data + "/" + ringsName }

// carRings reads the car's base: nil when there is none or a damaged one.
func (a *App) carRings(j *Job) (r *Rings, there bool, err error) {
	var b bytes.Buffer
	err = a.linked(j, func() error {
		b.Reset()
		q := quote(a.car.P.rings())
		out, err := a.car.sh(fmt.Sprintf("[ -f %s ] && ls -l %s", q, q))
		es := parseLsAll(out)
		if there = len(es) == 1; err != nil || !there || es[0].Size > 8<<20 {
			return err
		}
		j.total(es[0].Size)
		j.what(ringsName)
		return a.car.read(a.car.P.rings(), &b, j.add)
	})
	if err == nil && there {
		r, _ = parseRings(b.Bytes())
	}
	return
}

// putRings brings the base into the car unless the car's is as new. It answers what happened.
func (a *App) putRings(j *Job, r *Rings) (string, error) {
	c, p := a.car, a.car.P
	j.step("Sprawdzam bazę rond w aucie")
	var info CarInfo
	if err := a.linked(j, func() (err error) { info, err = c.requireG31(false); return }); err != nil {
		return "", err
	}
	old, there, err := a.carRings(j)
	if err != nil {
		return "", err
	}
	switch {
	case old != nil && old.Hash == r.Hash:
		return fmt.Sprintf("Baza rond w aucie jest już taka sama (mapa z %s).", r.day()), nil
	case old != nil && old.Date > r.Date:
		return fmt.Sprintf("W aucie jest nowsza baza rond (mapa z %s), więc ją zostawiam.", old.day()), nil
	case old == nil && there:
		j.note("Baza rond w aucie jest uszkodzona, wymieniam ją.")
	}
	if info.FreeKB >= 0 && info.FreeKB < int64(len(r.data))/1024*2+1024 {
		return "", msgf("W radiu jest za mało miejsca: %d MB wolnego.", info.FreeKB/1024)
	}
	j.step("Wysyłam bazę rond (mapa z %s) i czytam ją z powrotem", r.day())
	next := p.rings() + ".new"
	err = a.linked(j, func() error {
		j.total(int64(len(r.data)) * 2)
		j.what(ringsName)
		if err := c.write(next, r.data, j.add); err != nil {
			return err
		}
		var back bytes.Buffer
		if err := c.read(next, &back, j.add); err != nil {
			return err
		}
		if !bytes.Equal(back.Bytes(), r.data) {
			c.sh("rm -f " + quote(next))
			return msgf("Baza rond nie dotarła w całości do auta. Zostaje ta, która była.")
		}
		_, err := c.sh(fmt.Sprintf("chmod 644 %[1]s && mv -f %[1]s %[2]s || exit 1", quote(next), quote(p.rings())))
		return err
	})
	if err != nil {
		if c.connected() {
			c.sh("rm -f " + quote(next))
		}
		return "", err
	}
	return fmt.Sprintf("Baza rond jest w aucie: mapa z %s, rond: %d.", r.day(), r.N), nil
}

func (a *App) updateRings(j *Job) error {
	r, err := a.newestRings()
	if err != nil {
		return err
	}
	if r == nil {
		return msgf("Nie mam bazy rond. Powinna być w %s albo w paczce.", filepath.Join(a.Root, "osm-ronda"))
	}
	s, err := a.putRings(j, r)
	if err == nil {
		j.setResult(s)
	}
	return err
}

// install puts a package into the car, then its roundabout base when that is newer.
func (a *App) install(j *Job, dir string) error {
	if err := a.installProgram(j, dir); err != nil {
		return err
	}
	r, _ := loadRings(dir)
	if r == nil {
		return nil
	}
	s, err := a.putRings(j, r)
	if err != nil {
		j.note("Program jest wgrany, ale baza rond nie: %v HUD pokaże zwykłe ikony rond. Spróbuj potem w zakładce „Baza rond”.", err)
		return nil
	}
	j.mu.Lock()
	j.Result += " " + s
	j.mu.Unlock()
	return nil
}
