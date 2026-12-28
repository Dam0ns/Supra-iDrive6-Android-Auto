// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0

package main

// The way to the head unit: this PC -> USB cable (adb forward) or tunnel (tunnel.go) -> NBTApps on the phone -> Bluetooth -> the unit's SSH.
// The unit runs QNX 6.5 with few tools (no cksum, no sync), so everything here uses only sh, cat, ls, dd, mv, cp, rm,
// mkdir, chmod, df, mount and pidin, and files are compared by reading them back.

import (
	"bytes"
	"context"
	"errors"
	"fmt"
	"io"
	"net"
	"os"
	"os/exec"
	"path/filepath"
	"regexp"
	"strconv"
	"strings"
	"sync"
	"time"

	"golang.org/x/crypto/ssh"
)

const pkgID = "com.github.sq00ky.android-auto"

// Where things are in the car. The tests put a folder in front.
type Paths struct{ App, Data, Plugin, PluginOld, Hand, X4, Mnt, Shm, SysDisk, Opt string }

func carPaths(root string) Paths {
	return Paths{
		App:       root + "/var/opt/nbtapp/apps/" + pkgID,
		Data:      root + "/var/opt/nbtapp/data/" + pkgID,
		Plugin:    root + "/opt/hmi/ID5/data/ro/Plugins/NbtAad",
		PluginOld: root + "/opt/nbt-wgraj-old",
		Hand:      root + "/var/opt/aa",
		X4:        root + "/var/opt/aa-cp",
		Mnt:       root + "/mnt",
		Shm:       root + "/dev/shmem",
		SysDisk:   root + "/fs/sda0",
		Opt:       root + "/opt",
	}
}

// Msg is an error written for Damian: what is wrong and what to do.
type Msg string

func (m Msg) Error() string { return string(m) }

func msgf(f string, a ...any) error { return Msg(fmt.Sprintf(f, a...)) }

var errLink = errors.New("link lost")

type CarInfo struct {
	Connected  bool     `json:"connected"`
	Car        string   `json:"car"` // g31, x4, unknown
	KeyKnown   bool     `json:"keyKnown"`
	KeyPrint   string   `json:"keyPrint"`
	Node       string   `json:"node"`
	Running    bool     `json:"running"`
	Gear       string   `json:"gear"` // P, other, unknown
	Sticks     []string `json:"sticks"`
	Unfinished bool     `json:"unfinished"`
	FreeKB     int64    `json:"freeKB"`
	At         string   `json:"at"`
	dd         bool
}

type Car struct {
	mu     sync.Mutex
	app    *App
	client *ssh.Client
	key    ssh.PublicKey
	port   string // the local end of the adb forward
	P      Paths
	// The tests set this; otherwise adb makes the way to the phone.
	dialAddr string
}

func quote(s string) string { return "'" + strings.ReplaceAll(s, "'", `'\''`) + "'" }

// ---- adb

func (c *Car) adbPath() (string, error) {
	name := "adb"
	if filepath.Separator == '\\' {
		name = "adb.exe"
	}
	for _, p := range []string{
		filepath.Join(c.app.Root, "car-link", "platform-tools", name),
		filepath.Join(c.app.Root, "platform-tools", name),
		filepath.Join(c.app.Exe, "platform-tools", name),
	} {
		if st, err := os.Stat(p); err == nil && !st.IsDir() {
			return p, nil
		}
	}
	if p, err := exec.LookPath(name); err == nil {
		return p, nil
	}
	return "", msgf("Nie mam programu adb. Powinien być w %s.", filepath.Join(c.app.Root, "car-link", "platform-tools"))
}

func (c *Car) adb(args ...string) (string, error) {
	p, err := c.adbPath()
	if err != nil {
		return "", err
	}
	ctx, cancel := context.WithTimeout(context.Background(), 25*time.Second)
	defer cancel()
	cmd := exec.CommandContext(ctx, p, args...)
	hideWindow(cmd)
	cmd.WaitDelay = 2 * time.Second // the adb server it may start keeps the pipes
	out, err := cmd.CombinedOutput()
	if errors.Is(err, exec.ErrWaitDelay) {
		err = nil
	}
	return string(out), err
}

// parseDevices finds the one phone that has allowed USB debugging.
func parseDevices(out string) (string, error) {
	var ready []string
	waiting := false
	for _, l := range strings.Split(out, "\n") {
		f := strings.Fields(l)
		if len(f) < 2 || strings.HasPrefix(l, "List of") || strings.HasPrefix(l, "*") {
			continue
		}
		switch f[1] {
		case "device":
			ready = append(ready, f[0])
		case "unauthorized", "authorizing":
			waiting = true
		}
	}
	switch {
	case len(ready) == 1:
		return ready[0], nil
	case len(ready) > 1:
		return "", msgf("Widzę więcej niż jeden telefon. Zostaw podłączony tylko ten z NBTApps.")
	case waiting:
		return "", msgf("Telefon czeka na zgodę: odblokuj go i zatwierdź „Zezwolić na debugowanie USB?”.")
	}
	return "", msgf("Nie widzę telefonu. Podłącz go kablem USB i sprawdź, czy debugowanie USB jest włączone.")
}

// ---- connecting

func (c *Car) connected() bool { c.mu.Lock(); defer c.mu.Unlock(); return c.client != nil }

func (c *Car) Close() {
	c.mu.Lock()
	cl := c.client
	c.client = nil
	c.mu.Unlock()
	if cl != nil {
		cl.Close()
	}
}

func (c *Car) drop(cl *ssh.Client) {
	c.mu.Lock()
	if c.client == cl {
		c.client = nil
	}
	c.mu.Unlock()
	cl.Close()
}

// hostKeyOrder asks for the kinds of key we know first, so that a unit with several shows the known one.
func hostKeyOrder(known []ssh.PublicKey) []string {
	var out []string
	add := func(a ...string) {
		for _, x := range a {
			dup := false
			for _, y := range out {
				dup = dup || x == y
			}
			if !dup {
				out = append(out, x)
			}
		}
	}
	for _, k := range known {
		if k.Type() == ssh.KeyAlgoRSA {
			add(ssh.KeyAlgoRSASHA512, ssh.KeyAlgoRSASHA256, ssh.KeyAlgoRSA)
		} else {
			add(k.Type())
		}
	}
	add(ssh.KeyAlgoED25519, ssh.KeyAlgoECDSA256, ssh.KeyAlgoECDSA384, ssh.KeyAlgoECDSA521,
		ssh.KeyAlgoRSASHA512, ssh.KeyAlgoRSASHA256, ssh.KeyAlgoRSA)
	return out
}

// Connect opens the link when there is none. The key must be readable (App.signer).
func (c *Car) Connect() error {
	if c.connected() {
		return nil
	}
	signer, err := c.app.signer()
	if err != nil {
		return err
	}
	var hostKey ssh.PublicKey
	conf := &ssh.ClientConfig{
		User:              "root",
		Auth:              []ssh.AuthMethod{ssh.PublicKeys(signer)},
		HostKeyAlgorithms: hostKeyOrder(append(c.app.knownKeys("g31"), c.app.knownKeys("x4")...)),
		// Any key gets as far as reading. Writing needs the G31's known one: requireG31.
		HostKeyCallback: func(_ string, _ net.Addr, k ssh.PublicKey) error { hostKey = k; return nil },
		Timeout:         20 * time.Second,
	}
	try := func(addr string) (*ssh.Client, error) {
		conn, err := net.DialTimeout("tcp", addr, conf.Timeout)
		if err != nil {
			return nil, err
		}
		conn.SetDeadline(time.Now().Add(40 * time.Second)) // the whole handshake
		sc, ch, rq, err := ssh.NewClientConn(conn, addr, conf)
		if err != nil {
			conn.Close()
			return nil, err
		}
		conn.SetDeadline(time.Time{})
		return ssh.NewClient(sc, ch, rq), nil
	}
	var cl *ssh.Client
	if c.dialAddr != "" {
		if cl, err = try(c.dialAddr); err != nil {
			return connectMsg(err)
		}
	} else if c.app.byTunnel() {
		t := c.app.tunnel()
		if !t.alive() {
			return errCode
		}
		if cl, err = try(t.addr); err != nil {
			if !t.alive() {
				return errCode
			}
			return connectMsg(err)
		}
	} else {
		out, err := c.adb("devices")
		if err != nil {
			var m Msg
			if errors.As(err, &m) {
				return err
			}
			return msgf("adb nie działa: %s", strings.TrimSpace(out))
		}
		serial, err := parseDevices(out)
		if err != nil {
			return err
		}
		var last error
		for port := 2222; port <= 2231 && cl == nil; port++ {
			out, err := c.adb("-s", serial, "forward", "tcp:0", fmt.Sprintf("tcp:%d", port))
			local := strings.TrimSpace(out)
			if _, e := strconv.Atoi(local); err != nil || e != nil {
				return msgf("adb nie otworzył drogi do telefonu: %s", local)
			}
			cl, err = try("127.0.0.1:" + local)
			if cl != nil {
				c.port = local
				break
			}
			c.adb("-s", serial, "forward", "--remove", "tcp:"+local)
			if last == nil || strings.Contains(err.Error(), "authenticate") {
				last = err
			}
			if strings.Contains(err.Error(), "authenticate") {
				break
			}
		}
		if cl == nil {
			return connectMsg(last)
		}
	}
	c.mu.Lock()
	c.client, c.key = cl, hostKey
	c.mu.Unlock()
	go c.watch(cl)
	return nil
}

func connectMsg(err error) error {
	if err != nil && strings.Contains(err.Error(), "authenticate") {
		return msgf("Auto odrzuciło klucz tego laptopa. Dodaj go w NBTApps: SSH > SSH from other apps > Add key (klucz skopiujesz w zakładce Klucz).")
	}
	return msgf("Telefon jest, ale nie ma drogi do auta. W NBTApps połącz się z radiem, włącz SSH, a potem SSH from other apps > Let other apps connect.")
}

// watch closes a link that no longer answers, so that nothing waits for ever.
func (c *Car) watch(cl *ssh.Client) {
	for {
		time.Sleep(15 * time.Second)
		done := make(chan error, 1)
		go func() { _, _, err := cl.SendRequest("keepalive@openssh.com", true, nil); done <- err }()
		select {
		case err := <-done:
			if err == nil {
				continue
			}
		case <-time.After(45 * time.Second):
		}
		c.drop(cl)
		return
	}
}

// ---- running things

func (c *Car) exec(cmd string, in io.Reader, out io.Writer) error {
	c.mu.Lock()
	cl := c.client
	c.mu.Unlock()
	if cl == nil {
		return errLink
	}
	s, err := cl.NewSession()
	if err != nil {
		c.drop(cl)
		return errLink
	}
	defer s.Close()
	var eb bytes.Buffer
	s.Stdin, s.Stdout, s.Stderr = in, out, &eb
	err = s.Run(cmd)
	var exit *ssh.ExitError
	switch {
	case err == nil:
		return nil
	case errors.As(err, &exit):
		return fmt.Errorf("exit %d: %s", exit.ExitStatus(), strings.TrimSpace(eb.String()))
	}
	c.drop(cl)
	return errLink
}

// sh runs a script and returns what it printed. The last line proves that it ran to its end.
func (c *Car) sh(script string) (string, error) {
	var out bytes.Buffer
	err := c.exec("sh -s", strings.NewReader(script+"\necho __END__\n"), &out)
	text := out.String()
	if err != nil {
		return text, err
	}
	if !strings.HasSuffix(strings.TrimRight(text, "\n"), "__END__") {
		return text, fmt.Errorf("the script stopped early: %s", strings.TrimSpace(text))
	}
	return strings.TrimSuffix(strings.TrimRight(text, "\n"), "__END__"), nil
}

type countWriter struct {
	w io.Writer
	f func(int)
}

func (w countWriter) Write(b []byte) (int, error) { n, err := w.w.Write(b); w.f(n); return n, err }

type countReader struct {
	r io.Reader
	f func(int)
}

func (r countReader) Read(b []byte) (int, error) { n, err := r.r.Read(b); r.f(n); return n, err }

func noCount(int) {}

// read copies a file from the car into w.
func (c *Car) read(path string, w io.Writer, f func(int)) error {
	return c.exec("cat "+quote(path), nil, countWriter{w, f})
}

func (c *Car) write(path string, data []byte, f func(int)) error {
	return c.exec("cat > "+quote(path), countReader{bytes.NewReader(data), f}, io.Discard)
}

// ---- what is there

type Entry struct {
	Path  string
	Size  int64
	Stamp string // the date as ls prints it: only to tell a file from a later one of the same name
}

// "-rw-rw-rw-  1 root  root   123 Dec 22 14:05 /mnt/umass/x" -> Entry; not a plain file: false.
func parseLs(l string) (Entry, bool) {
	l = strings.TrimRight(l, "\r")
	if !strings.HasPrefix(l, "-") {
		return Entry{}, false
	}
	var pos [9]int
	n, in := 0, false
	for i := 0; i < len(l) && n < 9; i++ {
		sp := l[i] == ' ' || l[i] == '\t'
		if !sp && !in {
			pos[n] = i
			n++
		}
		in = !sp
	}
	if n < 9 {
		return Entry{}, false
	}
	f := strings.Fields(l)
	size, err := strconv.ParseInt(f[4], 10, 64)
	if err != nil {
		return Entry{}, false
	}
	return Entry{l[pos[8]:], size, strings.Join(f[5:8], " ")}, true
}

func parseLsAll(out string) []Entry {
	var es []Entry
	for _, l := range strings.Split(out, "\n") {
		if e, ok := parseLs(l); ok {
			es = append(es, e)
		}
	}
	return es
}

var runningRe = regexp.MustCompile(`(^|[\s/])(nbt-aad|kombi-player)(\s|$)`)

func (c *Car) Info() (CarInfo, error) {
	p := c.P
	out, err := c.sh(fmt.Sprintf(`
echo "node=$(uname -n)"
( dd if=/dev/null of=/dev/null ) >/dev/null 2>&1 && echo dd=1
[ -d %[1]s ] && echo app=1
[ -d %[2]s ] && echo x4=1
[ -f %[3]s/nbt-wgraj.stan ] && echo unfinished=1
[ -f %[4]s/nbt-aad-gear ] && echo "gear=$(cat %[4]s/nbt-aad-gear)"
for d in %[5]s/umass*; do [ -d "$d" ] && [ -w "$d" ] && echo "stick=$d"; done
df -k %[3]s 2>/dev/null | while read -r l; do echo "df=$l"; done
P=$(pidin ar 2>/dev/null) && echo pidin=1
echo "$P" | while read -r l; do echo "proc=$l"; done`, p.App, p.X4, p.Data, p.Shm, p.Mnt))
	if err != nil {
		return CarInfo{}, err
	}
	c.mu.Lock()
	key := c.key
	c.mu.Unlock()
	return c.parseInfo(out, key)
}

func (c *Car) parseInfo(out string, key ssh.PublicKey) (CarInfo, error) {
	i := CarInfo{Connected: true, Gear: "unknown", FreeKB: -1, Car: "unknown", At: time.Now().Format("15:04:05")}
	var app, x4, pidin bool
	for _, l := range strings.Split(out, "\n") {
		k, v, _ := strings.Cut(strings.TrimSpace(l), "=")
		switch k {
		case "node":
			i.Node = v
		case "app":
			app = true
		case "x4":
			x4 = true
		case "dd":
			i.dd = true
		case "unfinished":
			i.Unfinished = true
		case "gear":
			if n, err := strconv.Atoi(strings.TrimSpace(strings.TrimPrefix(v, "gear"))); err == nil && n >= 1 {
				i.Gear = "other"
				if n == 3 {
					i.Gear = "P"
				}
			}
		case "stick":
			i.Sticks = append(i.Sticks, v)
		case "df":
			if n := parseDf(v); n >= 0 {
				i.FreeKB = n
			}
		case "pidin":
			pidin = true
		case "proc":
			i.Running = i.Running || runningRe.MatchString(v)
		}
	}
	if !pidin {
		return i, msgf("Nie mogę odczytać listy programów w radiu, więc nie wiem, czy Android Auto działa. Spróbuj połączyć się ponownie.")
	}
	g31Key, x4Key := c.app.isKnown("g31", key), c.app.isKnown("x4", key)
	i.KeyKnown = g31Key
	if key != nil {
		i.KeyPrint = ssh.FingerprintSHA256(key)
	}
	switch {
	case x4 || (x4Key && !g31Key):
		i.Car = "x4"
	case app && g31Key && i.Node == "hu-omap":
		i.Car = "g31"
	}
	return i, nil
}

// The free kB in df's last line: the number before the "12%" column.
func parseDf(l string) int64 {
	f := strings.Fields(l)
	for n := range f {
		if n > 0 && strings.HasSuffix(f[n], "%") {
			if v, err := strconv.ParseInt(f[n-1], 10, 64); err == nil {
				return v
			}
		}
	}
	return -1
}

// requireG31 stands before everything that writes.
func (c *Car) requireG31(stopped bool) (CarInfo, error) {
	i, err := c.Info()
	if err != nil {
		return i, err
	}
	c.app.setInfo(i)
	switch {
	case i.Car == "x4":
		return i, msgf("To jest X4, a ten program zmienia tylko G31. Niczego nie ruszyłem.")
	case i.Car != "g31":
		return i, msgf("Nie rozpoznaję tego auta jako Twojego G31, więc niczego nie zmieniam. Jeśli to na pewno G31, potwierdź to u góry okna.")
	case stopped && i.Running:
		return i, msgf("Android Auto działa. W menu Android Auto na iDrive naciśnij Force Stop i spróbuj jeszcze raz.")
	}
	return i, nil
}
