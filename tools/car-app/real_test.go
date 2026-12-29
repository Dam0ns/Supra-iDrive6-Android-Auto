// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0

package main

import (
	"bytes"
	"os"
	"path/filepath"
	"strings"
	"testing"
	"time"
)

// A dry run with real packages: the made-up car has OLD, then NEW goes in, is checked and goes back from the copy.
// Only reads the packages, works in a temp folder, talks to 127.0.0.1 only.
//
//	CAR_APP_OLD=.../binaries-a CAR_APP_NEW=.../binaries-b [CAR_APP_LIBS=.../libs-g31] go test -count=1 -v -run TestRealPackages .
func TestRealPackages(t *testing.T) {
	from, to, libs := os.Getenv("CAR_APP_OLD"), os.Getenv("CAR_APP_NEW"), os.Getenv("CAR_APP_LIBS")
	if from == "" || to == "" {
		t.Skip("only on request")
	}
	b := newBench(t)
	copyIn := func(dir string) string {
		out := filepath.Join(b.Root, filepath.Base(dir))
		es, err := os.ReadDir(dir)
		must(t, err)
		for _, e := range es {
			if e.Type().IsRegular() {
				x, err := os.ReadFile(filepath.Join(dir, e.Name()))
				must(t, err)
				put(t, filepath.Join(out, e.Name()), string(x))
			}
		}
		return out
	}
	from, to = copyIn(from), copyIn(to)
	b.pkgs = nil
	p, old := loadPackage(to), loadPackage(from)
	if len(p.Errors)+len(old.Errors) > 0 {
		t.Fatal(old.Errors, p.Errors)
	}
	t.Logf("PASS packages whole: %s %d/%d checksums, %s %d/%d", old.Name, old.Checked, len(old.Hashes), p.Name, p.Checked, len(p.Hashes))
	if p.Rings == nil {
		t.Fatal("no roundabout base in the new package")
	}
	t.Logf("PASS base: map of %s, %d roundabouts", p.Rings.day(), p.Rings.N)
	for _, d := range fileDefs {
		os.Remove(d.carPath(b.App.car.P))
		if x, ok := old.data[d.Name]; ok {
			put(t, d.carPath(b.App.car.P), string(x))
		}
	}
	if libs != "" {
		n := 0
		filepath.WalkDir(libs, func(f string, e os.DirEntry, err error) error {
			if err == nil && e.Type().IsRegular() && strings.Contains(e.Name(), ".so") {
				if x, err := os.ReadFile(f); err == nil {
					// a copy's name may carry its folder: lib_libm.so.2
					name := e.Name()[strings.LastIndex(e.Name(), "_lib")+1:]
					put(t, b.m.root+"/usr/lib/"+name, string(x))
					n++
				}
			}
			return nil
		})
		t.Logf("libraries of the car: %d", n)
	}
	b.App.car.Close()
	do := func(f func(*Job) error) *Job {
		j := newJob("test")
		stop := make(chan bool)
		go func() { // a question is answered with yes, and shown
			for {
				select {
				case <-stop:
					return
				case <-time.After(20 * time.Millisecond):
				}
				j.mu.Lock()
				q := j.Question
				j.mu.Unlock()
				if q != "" {
					t.Logf("QUESTION: %s", q)
					j.answer <- true
					time.Sleep(200 * time.Millisecond)
				}
			}
		}()
		j.finish(f(j))
		close(stop)
		return j
	}
	inst := func(dir string) *Job { return do(func(j *Job) error { return b.install(j, dir) }) }
	verify := func(dir string) *Job { return do(func(j *Job) error { return b.verify(j, dir) }) }
	baseIs := func(what string) {
		t.Helper()
		x, _ := os.ReadFile(b.App.car.P.rings())
		if !bytes.Equal(x, p.Rings.data) {
			t.Errorf("FAIL %s: the base in the car is not the package's", what)
		}
	}
	settings := func() string {
		out := ""
		for _, n := range []string{"hud-menu.conf", "hud-vector.conf", "nbt-aad.env", "usblog"} {
			x, err := os.ReadFile(b.App.car.P.Data + "/" + n)
			out += n + string(x) + "|"
			must(t, err)
		}
		return out
	}
	before := settings()
	check := func(what string, j *Job, text string) {
		t.Helper()
		want(t, j, "ok", text)
		t.Logf("PASS %s: %s", what, j.Result)
	}

	check("check before", verify(from), "Zgadza się")
	check("install", inst(to), "Baza rond jest w aucie")
	b.same(p.Name)
	baseIs("install")
	check("check after", verify(to), "Zgadza się")
	copies := b.backups()
	if len(copies) == 0 || copies[0].Was != old.Name || !copies[0].Complete {
		t.Fatalf("FAIL the copy: %+v", copies)
	}
	check("back from the copy", inst(copies[0].Dir), "Wgrane i sprawdzone")
	b.same(old.Name)
	baseIs("back")
	check("check after going back", verify(from), "Zgadza się")
	if settings() != before {
		t.Error("FAIL the settings changed")
	}

	// The link breaks once at many places of the whole install.
	var total int64
	for _, x := range p.data {
		total += int64(len(x))
	}
	total = total*4 + int64(len(p.Rings.data))*3
	done := 0
	const cuts = 12
	for n := int64(1); n <= cuts; n++ {
		os.Remove(b.App.car.P.rings())
		b.App.car.Close()
		b.m.budget.Store(total * n / (cuts + 1))
		j := inst(to)
		b.m.budget.Store(-1)
		if j.State != "ok" { // broken in the very switch: allowed when what is there is whole
			time.Sleep(300 * time.Millisecond)
			if v := verify(""); !strings.Contains(v.Result, old.Name) && !strings.Contains(v.Result, p.Name) {
				t.Errorf("FAIL link broken at %d/%d: %s, then %s", n, cuts+1, j.Result, v.Result)
			}
			t.Logf("link broken at %d/%d ended with: %s", n, cuts+1, j.Result)
		} else {
			b.same(p.Name)
			baseIs("broken link")
			done++
		}
		want(t, inst(from), "ok", "")
		b.same(old.Name)
	}
	if !t.Failed() {
		t.Logf("PASS link broken %d times: %d installs went on to the end, none left a mixture", cuts, done)
	}
}
