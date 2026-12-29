// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0

package main

import (
	"os"
	"os/exec"
	"path/filepath"
	"strings"
	"sync/atomic"
	"testing"
	"time"
)

// Marks and files left in the car by an earlier install that could not tidy up must never come back: the link breaks at
// every command of the next install.
func TestStaleMarks(t *testing.T) {
	b := newBench(t)
	p := b.App.car.P
	keep := p.Data + "/nbt-wgraj-old"
	for n := int64(1); ; n++ {
		for _, d := range fileDefs {
			x, _ := os.ReadFile(b.Root + "/binaries-old/" + d.Name)
			put(t, d.carPath(p), string(x))
		}
		for _, d := range fileDefs {
			put(t, keep+"/did."+d.Name, "")
			if d.Plugin {
				put(t, p.PluginOld+"/"+d.Name, "ancient")
			} else {
				put(t, keep+"/"+d.Name, "ancient")
			}
		}
		var at atomic.Int64
		f := func(c string) string {
			if at.Add(1) == n {
				b.m.budget.Store(0)
				return "true" // it never came to the car
			}
			return c
		}
		b.m.onExec.Store(&f)
		j := b.run(func(j *Job) error { return b.install(j, b.Root+"/binaries-new") })
		b.m.onExec.Store(nil)
		b.m.budget.Store(-1)
		time.Sleep(50 * time.Millisecond)
		v := b.run(func(j *Job) error { return b.verify(j, "") })
		if !strings.Contains(v.Result, "binaries-old") && !strings.Contains(v.Result, "binaries-new") {
			t.Errorf("link lost at command %d: %s, then %s", n, j.Result, v.Result)
		}
		if at.Load() < n {
			break
		}
	}
}

// pidin's list has the daemon in the middle, without arguments.
func TestRunningInTheMiddle(t *testing.T) {
	b := newBench(t)
	s := switchScript(b.App.car.P, fileDefs, nil, true)
	c := exec.Command("sh", "-s")
	put(t, b.m.root+"/procs", "  77 /x/nbt-aad\n  78 other --y\n")
	c.Env = append(os.Environ(), "PATH="+b.m.bin+":"+os.Getenv("PATH"))
	c.Stdin = strings.NewReader(s)
	out, _ := c.CombinedOutput()
	if !strings.Contains(string(out), "FAIL running") {
		t.Errorf("%s", out)
	}
	b.same("binaries-old")
}

// Going back fails too: the program must not say that the old version is there.
func TestUndoFails(t *testing.T) {
	b := newBench(t)
	f := func(c string) string {
		if c == "sh -s" {
			return `s=$(cat); case "$s" in *"echo UNDONE"*) mv() { return 1; };; esac; eval "$s"; case "$s" in *"echo SWITCHED"*) echo bad >> ` + b.App.car.P.App + `/kombi-player;; esac`
		}
		return c
	}
	b.m.onExec.Store(&f)
	j := b.run(func(j *Job) error { return b.install(j, b.Root+"/binaries-new") })
	if j.State != "fail" || strings.Contains(j.Result, "jest z powrotem") {
		t.Errorf("%s: %s", j.State, j.Result)
	}
}

// Cut off after the change, before the tidying: the same package again tidies up everything.
func TestTidyLater(t *testing.T) {
	b := newBench(t)
	p := b.App.car.P
	for _, d := range fileDefs {
		x, _ := os.ReadFile(b.Root + "/binaries-new/" + d.Name)
		put(t, d.carPath(p), string(x))
	}
	put(t, p.Data+"/nbt-wgraj.stan", "written\n")
	put(t, p.PluginOld+"/NbtAad.xml", "old")
	want(t, b.run(func(j *Job) error { return b.install(j, b.Root+"/binaries-new") }), "ok", "już jest w aucie")
	b.same("binaries-new")
}

func TestRevoked(t *testing.T) {
	b := newBench(t)
	put(t, b.Root+"/binaries-new/NIE-WGRYWAC.txt", "Znika rysunek ronda.\n")
	want(t, b.run(func(j *Job) error { return b.install(j, b.Root+"/binaries-new") }), "fail", "Znika rysunek ronda")
	for _, n := range []string{"binaries-debug6-ronda-noc", "binaries-debug7-ronda-noc", "binaries-pkg11-map1"} {
		must(t, os.Rename(filepath.Join(b.Root, "binaries-old"), filepath.Join(b.Root, n)))
		if len(loadPackage(filepath.Join(b.Root, n)).Errors) != 1 {
			t.Errorf("%s is not refused", n)
		}
		must(t, os.Rename(filepath.Join(b.Root, n), filepath.Join(b.Root, "binaries-old")))
	}
}

func TestTwoPrograms(t *testing.T) {
	b := newBench(t)
	other := newApp(b.Root, b.Root)
	wait := make(chan bool)
	must(t, b.App.start("first", func(*Job) error { <-wait; return nil }))
	if err := other.start("second", func(*Job) error { return nil }); err == nil || !strings.Contains(err.Error(), "Druga otwarta") {
		t.Error(err)
	}
	close(wait)
	for n := 0; n < 100; n++ {
		if err := other.start("second", func(*Job) error { return nil }); err == nil {
			return
		}
		time.Sleep(20 * time.Millisecond)
	}
	t.Error("still locked")
}

// A click meant for the last question must not answer the next one.
func TestOldAnswer(t *testing.T) {
	b := newBench(t)
	j := newJob("t")
	b.App.job = j
	got := make(chan bool)
	go func() { got <- j.ask("one", "yes"); got <- j.ask("two", "yes") }()
	answer := func(n int, yes bool) { b.do("answer", request{Asked: n, Yes: yes}) }
	until := func(n int) {
		for k := 0; k < 200; k++ {
			j.mu.Lock()
			ok := j.Asked == n && j.Question != ""
			j.mu.Unlock()
			if ok {
				return
			}
			time.Sleep(5 * time.Millisecond)
		}
		t.Fatal("no question")
	}
	until(1)
	answer(1, true)
	answer(1, true)
	if !<-got {
		t.Error("the first")
	}
	until(2)
	answer(1, true)
	answer(2, false)
	if <-got {
		t.Error("the second was answered by the click for the first")
	}
}
