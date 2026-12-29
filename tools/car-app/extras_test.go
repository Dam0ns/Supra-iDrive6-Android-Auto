// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0

package main

import (
	"archive/zip"
	"bytes"
	"encoding/binary"
	"io"
	"os"
	"path/filepath"
	"regexp"
	"strconv"
	"strings"
	"testing"
)

func base(date uint32, n int) string {
	var b bytes.Buffer
	b.WriteString("NRB1")
	binary.Write(&b, binary.LittleEndian, []uint32{date, uint32(n), uint32(n)})
	for i := 0; i < n; i++ {
		binary.Write(&b, binary.LittleEndian, []uint32{uint32(50000000 + i), 20000000, uint32(i)})
		b.Write([]byte{100, 0, 1, 0})
	}
	b.Write(make([]byte, 8*n))
	return b.String()
}

func TestRings(t *testing.T) {
	b := newBench(t)
	car := b.App.car.P.rings()
	want(t, b.run(b.updateRings), "fail", "Nie mam bazy rond")
	put(t, b.Root+"/osm-ronda/"+ringsName, base(20261101, 900))
	want(t, b.run(b.updateRings), "ok", "mapa z 2026-11-01, rond: 900")
	want(t, b.run(b.updateRings), "ok", "już taka sama")
	is := func(s string) {
		t.Helper()
		if x, _ := os.ReadFile(car); string(x) != s {
			t.Errorf("another base in the car (%d bytes)", len(x))
		}
		if m, _ := filepath.Glob(car + ".*"); len(m) > 0 {
			t.Errorf("left behind: %v", m)
		}
	}
	is(base(20261101, 900))

	// With a package, its checksum in the README; an older one and a rollback leave the newer base alone.
	newer := base(20261229, 1000)
	put(t, b.Root+"/binaries-new/"+ringsName, newer)
	f, _ := os.OpenFile(b.Root+"/binaries-new/README.txt", os.O_APPEND|os.O_WRONLY, 0)
	f.WriteString(hashOf([]byte(newer)) + "  " + ringsName + "\n")
	f.Close()
	b.pkgs = nil
	inst := func(d string) *Job {
		return b.run(func(j *Job) error { return b.install(j, filepath.Join(b.Root, d)) })
	}
	want(t, inst("binaries-new"), "ok", "mapa z 2026-12-29")
	b.same("binaries-new")
	is(newer)
	want(t, inst("binaries-old"), "ok", "Wgrane i sprawdzone")
	is(newer)
	put(t, b.Root+"/binaries-old/"+ringsName, base(20261101, 900))
	want(t, inst("binaries-old"), "ok", "nowsza baza rond")
	is(newer)
	v := b.run(func(j *Job) error { return b.verify(j, "") })
	rows := ""
	for _, r := range v.Rows {
		rows += strings.Join(r, "|") + "\n"
	}
	if !strings.Contains(rows, "Baza rond|mapa z 2026-12-29, rond: 1000, bez dróg dojazdu|") || !strings.Contains(rows, "Logi na pendrive|włączone|") {
		t.Error(rows)
	}

	// The link breaks on the way: it goes on, or the old base stays whole.
	must(t, os.Remove(car))
	b.App.car.Close()
	b.m.budget.Store(12000)
	b.pkgs = nil
	want(t, b.run(b.updateRings), "ok", "mapa z 2026-12-29")
	is(newer)
	put(t, car, "NRB1 rubbish")
	want(t, b.run(b.updateRings), "ok", "mapa z 2026-12-29")
	is(newer)

	for what, x := range map[string]string{"short": newer[:len(newer)-1], "long": newer + "x", "magic": "X" + newer[1:], "date": base(20261340, 5), "empty": base(20261229, 0)} {
		if _, err := parseRings([]byte(x)); err == nil {
			t.Errorf("%s: accepted", what)
		}
	}
	put(t, b.Root+"/binaries-new/"+ringsName, newer[:500])
	if p := loadPackage(b.Root + "/binaries-new"); len(p.Errors) == 0 {
		t.Error("a package with a damaged base")
	}
}

// roads for a base: two cells, three points
func roads(b string) string {
	r, err := parseRings([]byte(b))
	if err != nil {
		panic(err)
	}
	var o bytes.Buffer
	o.WriteString("NRW1")
	binary.Write(&o, binary.LittleEndian, []uint32{uint32(r.Date), uint32(r.N), r.arms, 6000, 2, 30000, 100, 10, 0, 20, 10000, 0xffffffff, 30000})
	o.Write(bytes.Repeat([]byte("abcdef"), 30000))
	return o.String()
}

func TestWays(t *testing.T) {
	b := newBench(t)
	p := b.App.car.P
	is := func(rings, ways string) {
		t.Helper()
		x, _ := os.ReadFile(p.rings())
		y, _ := os.ReadFile(p.ways())
		if string(x) != rings || string(y) != ways {
			t.Errorf("not these files in the car: %d and %d bytes", len(x), len(y))
		}
		if m, _ := filepath.Glob(p.Data + "/*.new"); len(m) > 0 {
			t.Errorf("left behind: %v", m)
		}
	}
	older, newer := base(20261101, 900), base(20261229, 1000)
	dir := b.Root + "/osm-ronda/"
	put(t, dir+ringsName, older)
	want(t, b.run(b.updateRings), "ok", "rond: 900.")
	is(older, "")
	put(t, dir+waysName, roads(older)) // the same base in the car: only the roads
	want(t, b.run(b.updateRings), "ok", "z drogami dojazdu")
	is(older, roads(older))
	want(t, b.run(b.updateRings), "ok", "już taka sama")
	put(t, dir+ringsName, newer)
	want(t, b.run(b.updateRings), "fail", "z innej bazy")
	is(older, roads(older))
	put(t, dir+waysName, roads(newer))
	want(t, b.run(b.updateRings), "ok", "2026-12-29")
	is(newer, roads(newer))
	must(t, os.Remove(p.ways())) // lost
	want(t, b.run(b.updateRings), "ok", "z drogami dojazdu")
	put(t, p.ways(), roads(older)) // another base's
	want(t, b.run(b.updateRings), "ok", "z drogami dojazdu")
	is(newer, roads(newer))

	// With a package, and a rollback leaves both.
	put(t, b.Root+"/binaries-new/"+ringsName, newer)
	put(t, b.Root+"/binaries-new/"+waysName, roads(newer))
	f, _ := os.OpenFile(b.Root+"/binaries-new/README.txt", os.O_APPEND|os.O_WRONLY, 0)
	f.WriteString(hashOf([]byte(roads(newer))) + "  " + waysName + "\n")
	f.Close()
	b.pkgs = nil
	if q := loadPackage(b.Root + "/binaries-new"); len(q.Errors)+len(q.Warnings) > 0 || !q.Rings.Ways {
		t.Error(q.Errors, q.Warnings)
	}
	must(t, os.Remove(p.rings()))
	must(t, os.Remove(p.ways()))
	inst := func(d string) *Job {
		return b.run(func(j *Job) error { return b.install(j, filepath.Join(b.Root, d)) })
	}
	want(t, inst("binaries-new"), "ok", "z drogami dojazdu")
	is(newer, roads(newer))
	want(t, inst("binaries-old"), "ok", "Wgrane i sprawdzone")
	is(newer, roads(newer))

	// The link breaks anywhere: it goes on to the end, both files whole.
	for cut := int64(12000); cut < 420000; cut += 38000 {
		put(t, p.rings(), older)
		put(t, p.ways(), roads(older))
		b.App.car.Close()
		b.m.budget.Store(cut)
		want(t, b.run(b.updateRings), "ok", "2026-12-29")
		b.m.budget.Store(-1)
		is(newer, roads(newer))
	}

	r, _ := parseRings([]byte(newer))
	good := roads(newer)
	for what, x := range map[string]string{"short": good[:len(good)-1], "long": good + "x", "magic": "X" + good[1:], "head": good[:20], "order": good[:40] + "\x01" + good[41:], "other": roads(older), "empty": ""} {
		if r.addWays([]byte(x)) == nil {
			t.Errorf("%s: accepted", what)
		}
	}
	put(t, b.Root+"/binaries-new/"+waysName, good[:5000])
	if q := loadPackage(b.Root + "/binaries-new"); len(q.Errors) == 0 {
		t.Error("a package with damaged roads")
	}
}

func TestPrivacy(t *testing.T) {
	keep := []string{
		"[VideoRate] phone frames=300 in 10.0 s (30.0 fps), requested=30 fps, decoder 30 fps",
		"[AA cluster] nav step: 0 t34 a90 n2 L- u1 1,2 #12, 350 m, road 14 bytes",
		"[AA cluster] road alert: type 3 (StaticSpeedCamera), 400 m, limit 50, average 0, direction 1, id 77",
		"[AA rings] base loaded: 9284 roundabouts, map of 20261229",
		"[   13.690] [NbtAadApp] CDS driving.DSCActive = '{\"DSCActive\":0}' -> 0 (initial)",
		"[VideoManager] screen event 3 window 5 id 'kombi_hw_1' vis 1 z 3",
		"[KombiMedia] capture: 5 packets to the KOMBI, 1 on the list port, iDrive's lists 1, answered 1",
	}
	for _, l := range keep {
		if got := cleanLine(l); got != l {
			t.Errorf("changed:\n%s\n%s", l, got)
		}
	}
	for l, secret := range map[string]string{
		"[Media] I Don't Wanna Dance - Eddy Grant [playing, Spotify, album Killer On The Rampage, 1s/2s]":                                                               "Wanna Eddy Killer",
		"[Media] Some [playing] Song - X [paused, Spotify, album Y [Deluxe], 1s/2s]":                                                                                    "Some Song Deluxe",
		"[KombiNav] SHOW type 4 -> direction 2 | 300 m | road 'Lipowa'":                                                                                                 "Lipowa",
		"[KombiNav] SHOW type 4 | road 'O'Hare' -> 'O'Hare St'":                                                                                                         "Hare",
		"[KombiNav] SHOW type 4 | road 'Lipo":                                                                                                                           "Lipo",
		"road Słowackiego 12 next":                                                                                                                                      "owackiego 12 next",
		"[Wireless] uap0: ip='192.168.1.1' bssid='AA:BB:CC:DD:EE:FF' ssid=MyCar psk=hunter22":                                                                           "MyCar hunter22 EE:FF",
		"[BluetoothManager] [ 12.1] ServiceRequest from the phone: 'Pixel' XX:XX:XX:XX:AE:12 service 'x'":                                                               "Pixel AE:12",
		"[MOSTLOG] +1234 normal tx=1 var=0/0 0100->0200 52/00 fkt=440 Status(C) tag=1 len=20: 01 02 a3 b4 c5 d6":                                                        "a3 b4",
		"[GPS] car GPS fix: 50.061234, 19.937654 (UTC 2026-12-27 18:00:00)":                                                                                             "50.06 19.93",
		"[    1.0] [NbtAadApp] CDS navigation.pos = '{\"GPSPosition\":{\"latitude\":50.1,\"longitude\":19.2}}' -> x":                                                    "50.1 19.2",
		"[    1.0] [NbtAadApp] CDS tuner -> src FM play 1 sid 4 station 'RMF' title 'Abc' artist 'Def'":                                                                 "RMF Abc Def",
		"vehicle WBA1234567890ABCD called +48 600 700 800 from a@b.pl":                                                                                                  "WBA123 600 b.pl",
		"[GPS] fix #7 18:00:01 (position hidden, NBT_VERBOSE=1 shows it) fix=3 hdop=9 vdop=9 speed=1234 heading=271 height=-215":                                        "1234 271 215",
		"[GPS] heading message #5 raw=18765 quality=0x00BF, longest gap 90 ms":                                                                                          "18765",
		"[AASession] >>> Sensor CAR_SPEED event #9 (13.7 m/s)":                                                                                                          "13.7",
		"[AASession] >>> Sensor LOCATION event #9 ((position hidden, NBT_VERBOSE=1 shows it), accuracy 5.0 m, speed 13.7 m/s, bearing 91.5 not sent, altitude 219.0 m)": "13.7 91.5 219",
		"saved to C:\\Users\\Someone\\dev":                                                                                                                              "Someone",
	} {
		got := cleanLine(l)
		for _, s := range strings.Fields(secret) {
			if strings.Contains(got, s) {
				t.Errorf("%q is still in %q", s, got)
			}
		}
	}

	b := newBench(t)
	put(t, b.Root+"/logi/20261229-1/nbt-aad.log", "road 'Lipowa'\r\nplain line\n"+strings.Repeat("x", 200000)+"\nlast\n")
	put(t, b.Root+"/logi/20261229-1/aa-frames/0001.png", "map")
	if p := b.pulled(); len(p) != 1 {
		t.Fatal(p)
	}
	want(t, b.run(func(j *Job) error { return b.share(j, "../logi/20261229-1") }), "ok", "20261229-1-do-wyslania.zip")
	z, err := zip.OpenReader(b.Root + "/logi/20261229-1-do-wyslania.zip")
	must(t, err)
	defer z.Close()
	if len(z.File) != 1 {
		t.Fatalf("%d files", len(z.File))
	}
	r, _ := z.File[0].Open()
	x, _ := io.ReadAll(r)
	if string(x) != "road '***'\nplain line\n***\nlast\n" {
		t.Errorf("%q", x)
	}
}

// Every error text in the code has its own number.
func TestErrorCodes(t *testing.T) {
	seen := map[string]bool{}
	for _, e := range errorDefs {
		if seen[e.code] || e.part == "" {
			t.Errorf("%s twice", e.code)
		}
		seen[e.code] = true
	}
	files, _ := filepath.Glob("*.go")
	used := map[string]bool{}
	for _, f := range files {
		if strings.HasSuffix(f, "_test.go") {
			continue
		}
		b, _ := os.ReadFile(f)
		for _, m := range regexp.MustCompile(`(?:msgf|Msg)\(("(?:[^"\\]|\\.)*")`).FindAllSubmatch(b, -1) {
			s, _ := strconv.Unquote(string(m[1]))
			if f == "tunnel.go" {
				s = strings.Replace(s, "Nie mam programu %s", "Nie mam programu "+clientName, 1)
			}
			if e := errorFor(s); e.code == "900" {
				t.Errorf("%s: no number for %q", f, s)
			} else {
				used[e.code] = true
			}
		}
	}
	for _, e := range errorDefs {
		if !used[e.code] && e.code != "109" {
			t.Errorf("%s is never used", e.code)
		}
	}
	b := newBench(t)
	j := b.run(func(j *Job) error { return b.install(j, b.Root+"/nothing") })
	if j.Code != "301" || len(j.Next) != 1 {
		t.Errorf("%s %v", j.Code, j.Next)
	}
}
