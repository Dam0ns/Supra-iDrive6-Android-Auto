// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0

package main

// The whole program against a made-up car: a real SSH server that runs the scripts with sh in a folder standing for the
// head unit's disk. uname, pidin and mount are small stand-ins.

import (
	"bytes"
	"crypto/ed25519"
	"crypto/rand"
	"debug/elf"
	"encoding/binary"
	"encoding/pem"
	"errors"
	"fmt"
	"io"
	"log"
	"net"
	"net/http"
	"net/http/httptest"
	"os"
	"os/exec"
	"path/filepath"
	"strings"
	"sync/atomic"
	"testing"
	"time"

	"golang.org/x/crypto/ssh"
)

type mockCar struct {
	t       testing.TB
	root    string
	bin     string
	addr    string
	host    ssh.Signer
	budget  atomic.Int64 // the link breaks after this many more bytes; below 0: never
	onExec  atomic.Pointer[func(string) string]
	refused atomic.Bool
}

func newSigner(t testing.TB) (ssh.Signer, ed25519.PrivateKey) {
	_, p, err := ed25519.GenerateKey(rand.Reader)
	if err != nil {
		t.Fatal(err)
	}
	s, _ := ssh.NewSignerFromKey(p)
	return s, p
}

func must(t testing.TB, err error) {
	t.Helper()
	if err != nil {
		t.Fatal(err)
	}
}

func put(t testing.TB, path, text string) {
	t.Helper()
	must(t, os.MkdirAll(filepath.Dir(path), 0o755))
	must(t, os.WriteFile(path, []byte(text), 0o755))
}

func newMock(t testing.TB, client ssh.PublicKey) *mockCar {
	m := &mockCar{t: t, root: t.TempDir(), bin: t.TempDir()}
	m.budget.Store(-1)
	m.host, _ = newSigner(t)
	put(t, m.bin+"/uname", "#!/bin/sh\necho hu-omap\n")
	put(t, m.bin+"/pidin", "#!/bin/sh\necho '     pid Arguments'; echo '  1 procnto'; cat "+m.root+"/procs 2>/dev/null; exit 0\n")
	put(t, m.bin+"/mount", "#!/bin/sh\necho \"$*\" >> "+m.root+"/mounts\ncase $1 in -uw) chmod 755 "+m.root+"/opt "+m.root+"/opt/hmi/ID5/data/ro/Plugins/NbtAad ;; esac\n")
	l, err := net.Listen("tcp", "127.0.0.1:0")
	must(t, err)
	t.Cleanup(func() { l.Close() })
	m.addr = l.Addr().String()
	conf := &ssh.ServerConfig{PublicKeyCallback: func(_ ssh.ConnMetadata, k ssh.PublicKey) (*ssh.Permissions, error) {
		if client != nil && !bytes.Equal(k.Marshal(), client.Marshal()) {
			return nil, errors.New("no")
		}
		return nil, nil
	}}
	conf.AddHostKey(m.host)
	go func() {
		for {
			c, err := l.Accept()
			if err != nil {
				return
			}
			if m.refused.Load() {
				c.Close()
				continue
			}
			go m.serve(c, conf)
		}
	}()
	return m
}

type cutConn struct {
	net.Conn
	m *mockCar
}

func (c cutConn) count(n int) {
	if b := c.m.budget.Load(); b >= 0 {
		if c.m.budget.Add(-int64(n)) < 0 {
			c.m.budget.Store(-1)
			c.Conn.Close()
		}
	}
}
func (c cutConn) Read(b []byte) (int, error)  { n, err := c.Conn.Read(b); c.count(n); return n, err }
func (c cutConn) Write(b []byte) (int, error) { c.count(len(b)); return c.Conn.Write(b) }

func (m *mockCar) serve(raw net.Conn, conf *ssh.ServerConfig) {
	_, chans, reqs, err := ssh.NewServerConn(cutConn{raw, m}, conf)
	if err != nil {
		return
	}
	go ssh.DiscardRequests(reqs)
	for nc := range chans {
		ch, rs, err := nc.Accept()
		if err != nil {
			return
		}
		go func() {
			for r := range rs {
				if r.Type != "exec" {
					r.Reply(false, nil)
					continue
				}
				r.Reply(true, nil)
				cmd := string(r.Payload[4:])
				if f := m.onExec.Load(); f != nil {
					cmd = (*f)(cmd)
				}
				c := exec.Command("sh", "-c", cmd)
				c.Env = append(os.Environ(), "PATH="+m.bin+":"+os.Getenv("PATH"))
				in, _ := c.StdinPipe()
				c.Stdout, c.Stderr = ch, ch.Stderr()
				c.Start()
				go func() { io.Copy(in, ch); in.Close() }()
				code := 0
				if err := c.Wait(); err != nil {
					code = 1
				}
				ch.SendRequest("exit-status", false, binary.BigEndian.AppendUint32(nil, uint32(code)))
				ch.Close()
			}
		}()
	}
}

// arm makes a small 32-bit ARM ELF file that carries text.
func arm(text string) string {
	var b bytes.Buffer
	h := elf.Header32{Ident: [16]byte{0x7f, 'E', 'L', 'F', 1, 1, 1}, Type: 2, Machine: uint16(elf.EM_ARM), Version: 1, Ehsize: 52}
	binary.Write(&b, binary.LittleEndian, h)
	return b.String() + pkgID + text
}

func makePackage(t testing.TB, dir, tag string, sums bool) {
	files := map[string]string{"nbt-aad": arm("daemon " + tag), "kombi-player": arm("player " + tag + strings.Repeat("x", 200000)),
		"car-data-reader": arm("reader"), "libNbtAad.so": arm("app " + tag), "NbtAad.xml": "<xml " + tag + "/>", "NbtAad.manifest": "manifest",
		"NbtAad_ALL_Texts.zip": "PK texts " + tag, "NbtAad_ALL_Images.zip": "PK images"}
	list := ""
	for n, s := range files {
		put(t, filepath.Join(dir, n), s)
		list += hashOf([]byte(s)) + "  " + n + "\n"
	}
	if sums {
		put(t, filepath.Join(dir, "README.txt"), list)
	}
}

type bench struct {
	*App
	m *mockCar
	t *testing.T
}

func newBench(t *testing.T) *bench {
	t.Parallel()
	log.SetOutput(io.Discard)
	sg, priv := newSigner(t)
	m := newMock(t, sg.PublicKey())
	root := t.TempDir()
	pb, err := ssh.MarshalPrivateKey(priv, "")
	must(t, err)
	put(t, root+"/car-link/id_ed25519_car", string(pem.EncodeToMemory(pb)))
	put(t, root+"/car-link/known_hosts", "nbt-car "+string(ssh.MarshalAuthorizedKey(m.host.PublicKey())))
	makePackage(t, root+"/binaries-old", "old", true)
	makePackage(t, root+"/binaries-new", "new", true)
	a := newApp(root, root)
	a.car.dialAddr, a.car.P, a.libRoot, a.retryWait, a.settle = m.addr, carPaths(m.root), m.root, 50*time.Millisecond, 300*time.Millisecond
	p := a.car.P
	for _, d := range fileDefs {
		b, _ := os.ReadFile(root + "/binaries-old/" + d.Name)
		put(t, d.carPath(p), string(b))
	}
	put(t, p.Shm+"/nbt-aad-gear", "gear 3\n")
	put(t, p.Data+"/usblog", "")
	put(t, p.Data+"/hud-menu.conf", "cruise_km = 5\nunknown = 7\n")
	put(t, p.Data+"/hud-vector.conf", "vector = off   # note\nalerts = on\ncomma = 1\naccent = #ffa600\n[big]\nline = 140\n")
	put(t, p.Data+"/nbt-aad.env", "NBT_KEEP_PF=1\nSECRET=p w'\"d\n")
	put(t, p.Hand+"/kombi-video", "g30\n")
	must(t, os.MkdirAll(p.Mnt+"/umass01200t7", 0o755))
	must(t, os.MkdirAll(p.SysDisk, 0o755))
	return &bench{a, m, t}
}

func (b *bench) run(f func(*Job) error) *Job {
	b.t.Helper()
	j := newJob("test")
	j.finish(f(j))
	return j
}

func (b *bench) car(name string) string {
	d, _ := fileDef(name)
	x, _ := os.ReadFile(d.carPath(b.App.car.P))
	return string(x)
}

func (b *bench) same(pkg string) {
	b.t.Helper()
	for _, d := range fileDefs {
		x, _ := os.ReadFile(filepath.Join(b.Root, pkg, d.Name))
		if b.car(d.Name) != string(x) {
			b.t.Errorf("%s in the car is not %s's", d.Name, pkg)
		}
	}
	p := b.App.car.P
	for _, f := range []string{p.Data + "/nbt-wgraj-new", p.Data + "/nbt-wgraj.stan", p.PluginOld} {
		if _, err := os.Stat(f); err == nil {
			b.t.Errorf("left behind: %s", f)
		}
	}
	for _, pat := range []string{p.App + "/*.nbtnew", p.Plugin + "/*.nbtnew"} {
		if m, _ := filepath.Glob(pat); len(m) > 0 {
			b.t.Errorf("left behind: %v", m)
		}
	}
}

func want(t *testing.T, j *Job, state, text string) {
	t.Helper()
	if j.State != state || !strings.Contains(j.Result, text) {
		t.Fatalf("state %s, result %q, want %s, %q; steps %+v", j.State, j.Result, state, text, j.Steps)
	}
}

func TestInstallVerifyRollback(t *testing.T) {
	b := newBench(t)
	inst := func(d string) *Job {
		return b.run(func(j *Job) error { return b.install(j, filepath.Join(b.Root, d)) })
	}
	want(t, inst("binaries-new"), "ok", "Wgrane i sprawdzone")
	b.same("binaries-new")
	if st, _ := os.Stat(b.App.car.P.App + "/nbt-aad"); st.Mode().Perm() != 0o755 {
		t.Errorf("mode %v", st.Mode())
	}
	if n, _ := filepath.Glob(b.App.car.P.Data + "/nbt-wgraj-old/*"); len(n) != 5 { // the five files that differ
		t.Errorf("kept in the car: %v", n)
	}
	want(t, inst("binaries-new"), "ok", "już jest w aucie")
	want(t, b.run(func(j *Job) error { return b.verify(j, filepath.Join(b.Root, "binaries-new")) }), "ok", "Zgadza się")
	want(t, b.run(func(j *Job) error { return b.verify(j, filepath.Join(b.Root, "binaries-old")) }), "warn", "Jest: binaries-new")
	want(t, b.run(func(j *Job) error { return b.verify(j, "") }), "ok", "binaries-new")
	bs := b.backups()
	first := bs[len(bs)-1]
	if first.Was != "binaries-old" || !first.Complete {
		t.Fatalf("backup %+v", first)
	}
	want(t, b.run(func(j *Job) error { return b.install(j, first.Dir) }), "ok", "Wgrane")
	b.same("binaries-old")
}

func TestLockedPartition(t *testing.T) {
	if os.Getuid() == 0 {
		// root writes anywhere, so the probe is made to fail instead
		t.Log("as root: the probe file's name is a folder")
	}
	b := newBench(t)
	must(t, os.Mkdir(b.App.car.P.Plugin+"/.nbt-wgraj", 0o755))
	want(t, b.run(func(j *Job) error { return b.install(j, b.Root+"/binaries-new") }), "ok", "Wgrane")
	b.same("binaries-new")
	m, _ := os.ReadFile(b.m.root + "/mounts")
	disk := b.App.car.P.SysDisk
	if string(m) != fmt.Sprintf("-uw %[1]s\n-ur %[1]s\n-uw %[1]s\n-ur %[1]s\n", disk) {
		t.Errorf("mounts:\n%s", m)
	}
}

func TestRefusals(t *testing.T) {
	b := newBench(t)
	p := b.App.car.P
	inst := func() *Job {
		return b.run(func(j *Job) error { return b.install(j, b.Root+"/binaries-new") })
	}
	put(t, b.m.root+"/procs", "  77 "+p.App+"/nbt-aad\n")
	want(t, inst(), "fail", "Force Stop")
	put(t, b.m.root+"/procs", "  78 kombi-player --x\n")
	want(t, inst(), "fail", "Force Stop")
	os.Remove(b.m.root + "/procs")
	put(t, p.Shm+"/nbt-aad-gear", "gear 5\n")
	want(t, inst(), "fail", "nie jest na P")
	put(t, p.Shm+"/nbt-aad-gear", "gear 3\n")
	must(t, os.MkdirAll(p.X4, 0o755))
	want(t, inst(), "fail", "X4")
	os.RemoveAll(p.X4)
	put(t, b.Root+"/car-link/known_hosts", "")
	want(t, inst(), "fail", "Nie rozpoznaję")
	b.App.car.Connect()
	must(t, b.trustG31())
	put(t, b.Root+"/binaries-new/nbt-aad", arm("damaged"))
	want(t, inst(), "fail", "Suma kontrolna nbt-aad")
	os.Remove(b.Root + "/binaries-new/NbtAad.xml")
	want(t, inst(), "fail", "Brakuje pliku NbtAad.xml")
	b.same("binaries-old")
	// A start of Android Auto between the last look and the change.
	makePackage(t, b.Root+"/binaries-new", "new", true)
	f := func(c string) string {
		return strings.Replace(c, "sh -s", "sed 's/^trap.*1 13/echo x nbt-aad > "+strings.ReplaceAll(b.m.root, "/", `\/`)+`\/procs/' | sh -s`, 1)
	}
	b.m.onExec.Store(&f)
	want(t, inst(), "fail", "właśnie się uruchomiło")
	b.same("binaries-old")
}

func TestUnknownGearAsks(t *testing.T) {
	b := newBench(t)
	os.Remove(b.App.car.P.Shm + "/nbt-aad-gear")
	for _, yes := range []bool{false, true} {
		j := newJob("t")
		j.answer <- yes
		j.finish(b.install(j, b.Root+"/binaries-new"))
		if yes {
			want(t, j, "ok", "Wgrane")
		} else {
			want(t, j, "warn", "Przerwane")
			b.same("binaries-old")
		}
	}
}

// Every rename and copy of the change fails once: the car must have the old version, whole.
func TestSwitchFailsAnywhere(t *testing.T) {
	b := newBench(t)
	for _, tool := range []string{"mv", "cp"} {
		for n := 1; ; n++ {
			count := b.m.root + "/count"
			put(t, count, "0")
			real, _ := exec.LookPath(tool)
			put(t, b.m.bin+"/"+tool, fmt.Sprintf("#!/bin/sh\nn=$(($(cat %[1]s)+1)); echo $n > %[1]s\n[ $n = %[2]d ] && exit 1\nexec %[3]s \"$@\"\n", count, n, real))
			j := b.run(func(j *Job) error { return b.install(j, b.Root+"/binaries-new") })
			os.Remove(b.m.bin + "/" + tool)
			if j.State == "ok" {
				if n < 4 {
					t.Fatalf("%s: only %d places tried", tool, n-1)
				}
				b.same("binaries-new")
				want(t, b.run(func(j *Job) error { return b.install(j, b.Root+"/binaries-old") }), "ok", "Wgrane")
				break
			}
			want(t, j, "fail", "wróciło do poprzedniej")
			b.same("binaries-old")
		}
	}
}

// The link breaks at many different moments: the program goes on by itself, and the car never keeps a mixture.
func TestLinkBreaks(t *testing.T) {
	b := newBench(t)
	from, to := "binaries-old", "binaries-new"
	for cut := int64(3000); cut < 1_300_000; cut += 41_000 {
		b.App.car.Close()
		b.m.budget.Store(cut)
		j := b.run(func(j *Job) error { return b.install(j, filepath.Join(b.Root, to)) })
		b.m.budget.Store(-1)
		if j.State == "ok" {
			b.same(to)
			from, to = to, from
			continue
		}
		time.Sleep(200 * time.Millisecond)
		v := b.run(func(j *Job) error { return b.verify(j, "") })
		if !strings.Contains(v.Result, from) && !strings.Contains(v.Result, to) {
			t.Fatalf("cut at %d: %s, then %s", cut, j.Result, v.Result)
		}
		if strings.Contains(v.Result, to) {
			from, to = to, from
		}
	}
}

func TestDamagedInTheCar(t *testing.T) { // what is read back after the change differs: the old version returns
	b := newBench(t)
	f := func(c string) string {
		if c == "sh -s" {
			return `s=$(cat); printf '%s\n' "$s" | sh -s; case "$s" in *"echo SWITCHED"*) echo bad >> ` + b.App.car.P.App + `/kombi-player;; esac`
		}
		return c
	}
	b.m.onExec.Store(&f)
	want(t, b.run(func(j *Job) error { return b.install(j, b.Root+"/binaries-new") }), "fail", "z powrotem poprzednia wersja")
	b.m.onExec.Store(nil)
	b.same("binaries-old")
}

func TestSettings(t *testing.T) {
	b := newBench(t)
	p := b.App.car.P
	get := func(k string) (string, string) {
		for _, o := range b.App.view.Options {
			if o.Key == k {
				return o.Value, o.From
			}
		}
		return "", ""
	}
	want(t, b.run(b.loadSettings), "ok", "odczytane")
	for k, w := range map[string]string{"usblog": "on auto", "most-log": "off auto", "cruise_km": "5 menu", "vector": "off plik", "alerts": "on plik", "comma": "on plik", "icon": "100 domyślne", "line": "100 domyślne", "kombi-video": "g30 auto"} {
		if v, f := get(k); v+" "+f != w {
			t.Errorf("%s: %s %s, want %s", k, v, f, w)
		}
	}
	j := b.run(func(j *Job) error {
		return b.changeSettings(j, map[string]string{"usblog": "off", "most-log": "on", "frames": "on", "icon": "90", "cruise_km": "", "layout": "3", "kombi-video": "auto"}, nil)
	})
	want(t, j, "ok", "Zapisane")
	x, _ := os.ReadFile(p.Data + "/hud-menu.conf")
	if string(x) != "layout = 3\nunknown = 7\nframes = on\nicon = 90\n" {
		t.Errorf("menu file:\n%s", x)
	}
	if _, err := os.Stat(p.Data + "/usblog"); err == nil {
		t.Error("usblog is still there")
	}
	if _, err := os.Stat(p.Data + "/most-log"); err != nil {
		t.Error("no most-log")
	}
	for _, bad := range []map[string]string{{"icon": "200"}, {"nope": "on"}, {"icon": "90\nx = 1"}, {"usblog": "; rm"}} {
		want(t, b.run(func(j *Job) error { return b.changeSettings(j, bad, nil) }), "fail", "Zła wartość")
	}
	copies := b.settingsCopies()
	want(t, b.run(func(j *Job) error { return b.restoreSettings(j, copies[len(copies)-1]) }), "ok", "z powrotem")
	x, _ = os.ReadFile(p.Data + "/hud-menu.conf")
	k, _ := os.ReadFile(p.Hand + "/kombi-video")
	_, err1 := os.Stat(p.Data + "/usblog")
	_, err2 := os.Stat(p.Data + "/most-log")
	if string(x) != "cruise_km = 5\nunknown = 7\n" || string(k) != "g30\n" || err1 != nil || err2 == nil {
		t.Errorf("not restored: %q %q %v %v", x, k, err1, err2)
	}
}

func TestLogs(t *testing.T)          { testLogs(t, true) }
func TestLogsWithoutDd(t *testing.T) { testLogs(t, false) }

func testLogs(t *testing.T, dd bool) {
	b := newBench(t)
	if !dd {
		put(t, b.m.bin+"/dd", "#!/bin/sh\nexit 1\n")
	}
	p := b.App.car.P
	stick := p.Mnt + "/umass01200t7"
	big := strings.Repeat("0123456789abcdef", 200000) // 3.2 MB
	put(t, stick+"/nbt-aad.log", big)
	put(t, stick+"/nbt-aad-app.log", "app\n")
	put(t, stick+"/private.txt", "no")
	put(t, stick+"/aa-frames/0001-t1-time.png", "png1")
	put(t, stick+"/aa-moments/0001-x/moment.json", "{}")
	put(t, p.Shm+"/nbt-aad.log", "ram")
	all := map[string]bool{"log": true, "frames": true, "moments": true}
	list := func() { want(t, b.run(func(j *Job) error { return b.listLogs(j, "auto") }), "ok", "Znalezione") }
	list()
	if n := len(b.App.list.Files); n != 5 {
		t.Fatalf("%d files: %+v", n, b.App.list.Files)
	}
	b.m.budget.Store(1_000_000) // breaks once in the big log
	j := b.run(func(j *Job) error { return b.pullLogs(j, all, false, 0, true) })
	want(t, j, "ok", "Zgrane 5 plików")
	got, _ := os.ReadFile(filepath.Join(j.Folder, "nbt-aad.log"))
	if string(got) != big {
		t.Fatalf("log is %d bytes, want %d", len(got), len(big))
	}
	if st, _ := os.Stat(stick + "/nbt-aad.log"); st.Size() != 0 {
		t.Error("the log was not emptied")
	}
	put(t, stick+"/nbt-aad.log", big)
	put(t, stick+"/aa-frames/0002-t1-time.png", "png2")
	put(t, b.m.root+"/procs", " 5 nbt-aad\n")
	list()
	j = b.run(func(j *Job) error { return b.pullLogs(j, all, false, 1, true) })
	want(t, j, "ok", "Zgrane 4 plików")
	got, _ = os.ReadFile(filepath.Join(j.Folder, "nbt-aad-koniec.log"))
	if len(got) < 1<<20 || !strings.HasSuffix(big, string(got)) {
		t.Errorf("tail of %d bytes", len(got))
	}
	if st, _ := os.Stat(stick + "/nbt-aad.log"); st.Size() == 0 {
		t.Error("a log copied in part was emptied")
	}
	want(t, b.run(func(j *Job) error { return b.listLogs(j, stick) }), "ok", "Znalezione")
	want(t, b.run(func(j *Job) error { return b.pullLogs(j, map[string]bool{"log": true}, false, 0, false) }), "ok", "Zgrane 2")
}

func TestSmallParts(t *testing.T) {
	if e, ok := parseLs("-rw-rw-rw-  1 root      root         123 Dec 22 14:05 /mnt/u/a b.png"); !ok || e.Size != 123 || e.Path != "/mnt/u/a b.png" {
		t.Errorf("%+v %v", e, ok)
	}
	if _, ok := parseLs("drwxr-xr-x  2 root root 4096 Dec 22 2026 /x"); ok {
		t.Error("a folder")
	}
	if parseDf("/dev/hd0t179  1000 400 600 40% /var") != 600 || parseDf("Filesystem 1K-blocks Used Available Use% Mounted") != -1 {
		t.Error("df")
	}
	for s, w := range map[string]bool{" 7 /var/x/nbt-aad --a": true, " 7 nbt-aad": true, " 7 /opt/nbtapp/agent": false, "3 sh -c nbt-aad.log": false, "4 kombi-player": true} {
		if runningRe.MatchString(s) != w {
			t.Errorf("%q", s)
		}
	}
	if s, err := parseDevices("List of devices attached\nABC\tdevice\n"); s != "ABC" || err != nil {
		t.Error(s, err)
	}
	for _, s := range []string{"List of devices attached\n\n", "A\tunauthorized\n", "A\tdevice\nB\tdevice\n"} {
		if _, err := parseDevices(s); err == nil {
			t.Errorf("%q", s)
		}
	}
	for r, w := range map[string]bool{"aa-frames/1.png": true, "aa-frames/../../x": false, "/etc/x": false, `a\b`: false, "C:x": false} {
		if safeRel(r) != w {
			t.Error(r)
		}
	}
}

func TestKeysAndWindow(t *testing.T) {
	b := newBench(t)
	if b.newKey("short") == nil {
		t.Error("a short password")
	}
	must(t, b.newKey("dlugie haslo"))
	b.App.pass = ""
	if _, err := b.signer(); err != errPass {
		t.Error(err)
	}
	b.App.pass = "zle"
	if _, err := b.signer(); err == nil {
		t.Error("a wrong password")
	}
	b.App.pass = "dlugie haslo"
	if _, err := b.signer(); err != nil {
		t.Error(err)
	}
	if err := b.App.car.Connect(); err == nil || !strings.Contains(err.Error(), "Dodaj go w NBTApps") {
		t.Errorf("a key the car does not know: %v", err)
	}
	h := b.handler("tok", "127.0.0.1:1")
	ask := func(host, path, tok, method string) int {
		q := httptest.NewRequest(method, "http://"+host+path, strings.NewReader("{}"))
		q.Header.Set("X-Token", tok)
		w := httptest.NewRecorder()
		h.ServeHTTP(w, q)
		return w.Code
	}
	for _, c := range []struct {
		host, path, tok, method string
		code                    int
	}{{"127.0.0.1:1", "/api/state", "tok", "POST", 200}, {"127.0.0.1:1", "/api/state", "no", "POST", 403}, {"evil:1", "/api/state", "tok", "POST", 403},
		{"127.0.0.1:1", "/api/state", "tok", "GET", 403}, {"127.0.0.1:1", "/", "", "GET", 403}, {"127.0.0.1:1", "/?t=tok", "", "GET", 200}} {
		if got := ask(c.host, c.path, c.tok, c.method); got != c.code {
			t.Errorf("%+v: %d", c, got)
		}
	}
}

// CAR_APP_SERVE=1 go test -run TestServe: the window against the made-up car, for a look in a browser.
func TestServe(t *testing.T) {
	if os.Getenv("CAR_APP_SERVE") == "" {
		t.Skip("only on request")
	}
	b := newBench(t)
	put(t, b.App.car.P.Mnt+"/umass01200t7/nbt-aad.log", strings.Repeat("log line\n", 700000))
	for n := 1; n < 24; n++ {
		put(t, fmt.Sprintf("%s/umass01200t7/aa-frames/%04d-t1-time.png", b.App.car.P.Mnt, n), strings.Repeat("p", 90000))
	}
	makePackage(t, b.Root+"/binaries-debug3-lanes-rondo", "debug3", true)
	makePackage(t, b.Root+"/binaries-pkg17-rondo", "pkg17", true)
	makePackage(t, b.Root+"/binaries-pkg11-map1", "pkg11", true)
	put(t, b.Root+"/binaries-debug3-lanes-rondo/"+ringsName, base(20261229, 9284))
	b.leadTo(b.m.addr) // the window's "Przez tunel": token secret-token, code 482917
	if os.Getenv("CAR_APP_TUNNEL") != "" {
		b.App.car.dialAddr = ""
	}
	l, err := net.Listen("tcp", "127.0.0.1:0")
	must(t, err)
	os.WriteFile(os.Getenv("CAR_APP_SERVE"), []byte("http://"+l.Addr().String()+"/?t=tok"), 0o600)
	http.Serve(l, b.handler("tok", l.Addr().String()))
}

// The way through adb: the phone opened the third port, the first two are shut.
func TestAdb(t *testing.T) {
	b := newBench(t)
	shut, err := net.Listen("tcp", "127.0.0.1:0")
	must(t, err)
	t.Cleanup(func() { shut.Close() })
	go func() {
		for {
			c, err := shut.Accept()
			if err != nil {
				return
			}
			c.Close()
		}
	}()
	port := func(a string) string { _, p, _ := net.SplitHostPort(a); return p }
	calls := b.m.root + "/adb-calls"
	put(t, b.Root+"/car-link/platform-tools/adb", fmt.Sprintf(`#!/bin/sh
echo "$*" >> %s
case "$*" in
devices) printf 'List of devices attached\nPHONE\tdevice\n' ;;
*"tcp:0 tcp:2224") echo %s ;;
*"tcp:0 tcp:"*) echo %s ;;
esac
`, calls, port(b.m.addr), port(shut.Addr().String())))
	b.App.car.dialAddr = ""
	must(t, b.App.car.Connect())
	i, err := b.App.car.Info()
	must(t, err)
	if i.Car != "g31" || i.Gear != "P" || i.Running {
		t.Errorf("%+v", i)
	}
	log, _ := os.ReadFile(calls)
	if n := strings.Count(string(log), "--remove"); n != 2 {
		t.Errorf("%d forwards taken away:\n%s", n, log)
	}
}
