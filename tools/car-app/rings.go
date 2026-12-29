// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0

package main

// The roundabout base from OpenStreetMap (tools/osm-roundabouts, build.py). It is data, not a part of a build: it lies in
// the data folder, has its own date, and an older package or a rollback leaves it alone. nbt-aad reads it again when it
// changes, so nothing has to be restarted, and without it the HUD draws its usual icons.
//
// roundabout-ways.bin (ways.py) belongs to exactly one base: the roads that lead to its roundabouts. With it the car knows the
// roundabout from kilometres away; without it, or with another base's, from about 200 m.

import (
	"bytes"
	"encoding/binary"
	"fmt"
	"os"
	"path/filepath"
	"time"
)

const (
	ringsName = "roundabouts.bin"
	waysName  = "roundabout-ways.bin"
	waysHead  = 32
	waysMax   = 24 << 20
)

type Rings struct {
	Date int    `json:"date"` // of the map, YYYYMMDD
	N    int    `json:"n"`
	Hash string `json:"hash"`
	From string `json:"from"` // the folder it lies in
	Ways bool   `json:"ways"` // the roads to the roundabouts are there too
	data []byte
	ways []byte
	arms uint32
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
	return &Rings{Date: int(date), N: int(n), Hash: hashOf(b), data: b, arms: uint32(m)}, nil
}

// waysFit: this head, of a file that long, is one RoundaboutWays::load in the car accepts together with this base.
func (r *Rings) waysFit(head []byte, size int64) bool {
	if len(head) < waysHead || string(head[:4]) != "NRW1" {
		return false
	}
	h := func(i int) uint32 { return binary.LittleEndian.Uint32(head[4*i:]) }
	return h(1) == uint32(r.Date) && h(2) == uint32(r.N) && h(3) == r.arms && h(4) <= 60000 && h(7) >= 50 && h(7) <= 400 &&
		h(5) > 0 && h(5) <= 400000 && size == waysHead+(int64(h(5))+1)*8+int64(h(6))*6
}

func (r *Rings) addWays(b []byte) error {
	if !r.waysFit(b, int64(len(b))) {
		return msgf("Plik dróg do rond (%s) jest uszkodzony albo z innej bazy.", waysName)
	}
	u := binary.LittleEndian.Uint32
	cells, points := u(b[20:]), u(b[24:])
	for i := uint32(0); i < cells; i++ {
		c := b[waysHead+8*i:]
		if u(c) >= u(c[8:]) || u(c[4:]) > u(c[12:]) || u(c[12:]) > points {
			return msgf("Plik dróg do rond (%s) jest uszkodzony albo z innej bazy.", waysName)
		}
	}
	if u(b[waysHead+8*cells+4:]) != points {
		return msgf("Plik dróg do rond (%s) jest uszkodzony albo z innej bazy.", waysName)
	}
	r.Ways, r.ways = true, b
	return nil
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
	if err != nil {
		return nil, err
	}
	r.From = filepath.Base(dir)
	st, err = os.Stat(filepath.Join(dir, waysName))
	if err != nil {
		return r, nil
	}
	if st.Size() > waysMax {
		return nil, msgf("Plik dróg do rond (%s) jest uszkodzony albo z innej bazy.", waysName)
	}
	if b, err = os.ReadFile(filepath.Join(dir, waysName)); err != nil {
		return nil, err
	}
	if err := r.addWays(b); err != nil {
		return nil, err
	}
	return r, nil
}

// newestRings: the monthly update's file or a package's, whichever has the newer map; of
// the same map the one with the roads.
func (a *App) newestRings() (*Rings, error) {
	best, err := loadRings(filepath.Join(a.Root, "osm-ronda"))
	for _, p := range a.packages() {
		if p.Rings != nil && (best == nil || p.Rings.Date > best.Date || p.Rings.Date == best.Date && p.Rings.Ways && !best.Ways) {
			best = p.Rings
		}
	}
	if best != nil {
		err = nil
	}
	return best, err
}

func (p Paths) rings() string { return p.Data + "/" + ringsName }
func (p Paths) ways() string  { return p.Data + "/" + waysName }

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
	if r != nil {
		_, r.Ways, err = a.carWays(j, r)
	}
	return
}

// carWays looks at the size and the head of the car's roads file only: all of it takes a minute over Bluetooth, and it was
// read back whole before it got its name.
func (a *App) carWays(j *Job, r *Rings) (head []byte, fit bool, err error) {
	err = a.linked(j, func() error {
		head, fit = nil, false
		q := quote(a.car.P.ways())
		out, err := a.car.sh(fmt.Sprintf("[ -f %s ] && ls -l %s", q, q))
		es := parseLsAll(out)
		if err != nil || len(es) != 1 || es[0].Size < waysHead || es[0].Size > waysMax {
			return err
		}
		var b bytes.Buffer
		cmd := "cat " + q
		a.mu.Lock()
		dd := a.info.dd
		a.mu.Unlock()
		if dd {
			cmd = fmt.Sprintf("dd if=%s bs=%d count=1 2>/dev/null", q, waysHead)
		}
		if err := a.car.exec(cmd, nil, &b); err != nil {
			return err
		}
		if b.Len() >= waysHead {
			head = b.Bytes()[:waysHead]
			fit = r.waysFit(head, es[0].Size)
		}
		return nil
	})
	return
}

// putRings brings the base, and the roads that belong to it, into the car unless the car's are as new. It answers what
// happened.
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
	type file struct {
		name, path string
		data       []byte
	}
	base, roads := file{ringsName, p.rings(), r.data}, file{waysName, p.ways(), r.ways}
	files := []file{base}
	switch {
	case old != nil && old.Date > r.Date, old != nil && old.Date == r.Date && old.Ways && !r.Ways && old.Hash != r.Hash:
		return fmt.Sprintf("W aucie jest nowsza baza rond (mapa z %s), więc ją zostawiam.", old.day()), nil
	case old != nil && old.Hash == r.Hash:
		files = nil
	case old == nil && there:
		j.note("Baza rond w aucie jest uszkodzona, wymieniam ją.")
	}
	if r.Ways {
		head, fit, err := a.carWays(j, r)
		if err != nil {
			return "", err
		}
		if !fit || !bytes.Equal(head, r.ways[:waysHead]) { // the big one first
			files = append([]file{roads}, files...)
		}
	}
	if len(files) == 0 {
		return fmt.Sprintf("Baza rond w aucie jest już taka sama (mapa z %s).", r.day()), nil
	}
	var size int64
	for _, f := range files {
		size += int64(len(f.data))
	}
	if info.FreeKB >= 0 && info.FreeKB < size/1024+2048 {
		return "", msgf("W radiu jest za mało miejsca: %d MB wolnego.", info.FreeKB/1024)
	}
	j.step("Wysyłam bazę rond (mapa z %s) i czytam ją z powrotem", r.day())
	drop, move := "rm -f", ""
	for _, f := range files {
		next := quote(f.path + ".new")
		drop += " " + next
		// Again after a broken link: the first may have its name already.
		move += fmt.Sprintf("if [ -f %[1]s ]; then chmod 644 %[1]s && mv -f %[1]s %[2]s || exit 1; fi\n", next, quote(f.path))
	}
	send := func(f file) error {
		return a.linked(j, func() error {
			j.total(int64(len(f.data)) * 2)
			j.what(f.name)
			if err := c.write(f.path+".new", f.data, j.add); err != nil {
				return err
			}
			var back bytes.Buffer
			if err := c.read(f.path+".new", &back, j.add); err != nil {
				return err
			}
			if !bytes.Equal(back.Bytes(), f.data) {
				return msgf("Baza rond nie dotarła w całości do auta. Zostaje ta, która była.")
			}
			return nil
		})
	}
	for _, f := range files {
		if err = send(f); err != nil {
			break
		}
	}
	if err == nil { // both are there and whole: only now do they get their names
		err = a.linked(j, func() error { _, err := c.sh(move); return err })
	}
	if err != nil {
		if c.connected() {
			c.sh(drop)
		}
		return "", err
	}
	s := fmt.Sprintf("Baza rond jest w aucie: mapa z %s, rond: %d", r.day(), r.N)
	if r.Ways {
		s += ", z drogami dojazdu"
	}
	return s + ".", nil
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
