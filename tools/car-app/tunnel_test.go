// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0

package main

import (
	"fmt"
	"io"
	"log"
	"net"
	"os"
	"path/filepath"
	"strings"
	"testing"
	"time"
)

// This test program also plays nbt-relay-client.exe: it takes the address, token and code as the real one does, says the
// same things, and leads to the address in FAKE_CAR.
func TestMain(m *testing.M) {
	if car := os.Getenv("FAKE_CAR"); car != "" {
		fakeClient(car)
	}
	os.Exit(m.Run())
}

func fakeClient(car string) {
	var code string
	fmt.Scanln(&code)
	log.Printf("connecting to %s/ws/client with code %s-%s...", os.Getenv("NBT_RELAY_URL"), code[:3], code[3:])
	switch {
	case os.Getenv("NBT_RELAY_TOKEN") != "secret-token":
		log.Fatal("relay client error: relay handshake failed (401 Unauthorized): websocket: bad handshake")
	case code != "482917":
		log.Fatal("relay client error: pairing rejected: invalid or expired session code")
	}
	l, err := net.Listen("tcp", os.Args[2])
	if err != nil {
		log.Fatal(err)
	}
	log.Printf("paired! forwarding %s -> phone NBTApps", l.Addr())
	for {
		c, err := l.Accept()
		if err != nil {
			log.Fatal(err)
		}
		go func() {
			defer c.Close()
			d, err := net.Dial("tcp", car)
			if err != nil {
				return
			}
			go func() { io.Copy(d, c); d.Close() }()
			io.Copy(c, d)
		}()
	}
}

func (b *bench) leadTo(addr string) {
	me, err := os.Executable()
	must(b.t, err)
	put(b.t, filepath.Join(b.Root, clientName+".new"), fmt.Sprintf("#!/bin/sh\nFAKE_CAR=%s exec '%s' \"$@\"\n", addr, me))
	must(b.t, os.Rename(filepath.Join(b.Root, clientName+".new"), filepath.Join(b.Root, clientName)))
}

func newTunnelBench(t *testing.T) *bench {
	b := newBench(t)
	b.leadTo(b.m.addr)
	b.App.car.dialAddr = ""
	t.Cleanup(b.disconnect)
	must(t, b.setTunnel("relay.example:8443", "secret-token", false))
	return b
}

func TestTunnelCodes(t *testing.T) {
	b := newTunnelBench(t)
	if err := b.App.car.Connect(); err != errCode {
		t.Errorf("without a tunnel: %v", err)
	}
	for code, text := range map[string]string{"12345": "6 cyfr", "12345x": "6 cyfr", "111 111": "nie przyjął kodu"} {
		if err := b.startTunnel(code); err == nil || !strings.Contains(err.Error(), text) {
			t.Errorf("%s: %v", code, err)
		}
	}
	must(t, b.setTunnel("", "wrong", false))
	if err := b.startTunnel("482-917"); err == nil || !strings.Contains(err.Error(), "odrzucił token") {
		t.Errorf("a wrong token: %v", err)
	}
	must(t, b.setTunnel("", "secret-token", false))
	must(t, b.startTunnel("482 917"))
	must(t, b.App.car.Connect())
	i, err := b.App.car.Info()
	must(t, err)
	if i.Car != "g31" {
		t.Errorf("%+v", i)
	}
	state, _ := os.ReadFile(filepath.Join(b.Data, "stan.json"))
	if !strings.Contains(string(state), "wss://relay.example:8443") || strings.Contains(string(state), "secret-token") {
		t.Errorf("kept: %s", state)
	}
	old := b.tunnel()
	b.closeQuiet()
	if !old.alive() {
		t.Error("closed too early")
	}
	b.used = time.Now().Add(-tunnelQuiet - time.Minute)
	b.closeQuiet()
	if old.alive() || b.App.car.connected() {
		t.Error("a forgotten tunnel stays open")
	}
	for in, ok := range map[string]bool{"ws://x": false, "http://x": false, "https://x:1/": true, "x.duckdns.org": true, "": false, "wss://a:b@x": false} {
		if _, err := serverURL(in); (err == nil) != ok {
			t.Errorf("%q: %v", in, err)
		}
	}
}

// The tunnel dies again and again during an install, each time a new code goes in and the install goes on.
func TestTunnelDropsInstall(t *testing.T) {
	b := newTunnelBench(t)
	for n, pkg := range []string{"binaries-new", "binaries-old", "binaries-new"} {
		must(t, b.startTunnel("482917"))
		stop, helper := make(chan bool), make(chan int)
		go func() {
			drops := 0
			for at := time.Now(); ; time.Sleep(5 * time.Millisecond) {
				select {
				case <-stop:
					helper <- drops
					return
				default:
				}
				if x := b.tunnel(); !x.alive() {
					b.startTunnel("482917")
					at = time.Now()
				} else if drops < 6 && time.Since(at) > time.Duration(60+n*35)*time.Millisecond {
					x.stop()
					drops++
				}
			}
		}()
		j := b.run(func(j *Job) error { return b.install(j, filepath.Join(b.Root, pkg)) })
		stop <- true
		drops := <-helper
		want(t, j, "ok", "Wgrane i sprawdzone")
		b.same(pkg)
		if drops == 0 {
			t.Error("the tunnel never dropped")
		}
	}
}

// The new code belongs to a phone in another car: nothing is written there, and the job waits for the right one.
func TestTunnelOtherCar(t *testing.T) {
	b, other := newTunnelBench(t), newMock(t, nil)
	must(t, b.startTunnel("482917"))
	turn := 0
	j := b.run(func(j *Job) error {
		return b.linked(j, func() error {
			if turn++; turn > 1 {
				_, err := b.App.car.Info()
				return err
			}
			b.leadTo(other.addr)
			b.tunnel().stop()
			go func() {
				b.startTunnel("482917")
				for b.tunnel().alive() {
					time.Sleep(5 * time.Millisecond)
				}
				b.leadTo(b.m.addr)
				b.startTunnel("482917")
			}()
			return errLink
		})
	})
	if j.State != "ok" || turn != 2 {
		t.Errorf("%s %s, %d turns", j.State, j.Result, turn)
	}
	if s := fmt.Sprint(j.Steps); !strings.Contains(s, "inne auto") {
		t.Error(s)
	}
}
