// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0

// nbt-wgrywarka: a small Windows program that puts our Android Auto builds into the G31, checks them, fetches logs and
// pictures and changes settings, over the phone (NBTApps SSH). It shows its window in Edge, served from this PC only.
package main

import (
	"crypto/ed25519"
	"crypto/rand"
	"crypto/subtle"
	_ "embed"
	"encoding/hex"
	"encoding/json"
	"encoding/pem"
	"errors"
	"flag"
	"fmt"
	"io"
	"log"
	"net"
	"net/http"
	"os"
	"os/exec"
	"path/filepath"
	"runtime"
	"strings"
	"sync"
	"time"

	"golang.org/x/crypto/ssh"
)

const version = "1.3"

//go:embed ui.html
var page string

type State struct {
	G31 []string `json:"g31"` // host keys, as in authorized_keys
	X4  []string `json:"x4"`
	Key string   `json:"key"` // the private key's path
	// The way to the phone: "" is the cable, "tunnel" Damian's relay. The token is encrypted for this Windows user.
	Route  string `json:"route"`
	Server string `json:"server"`
	Token  string `json:"token"`
}

type App struct {
	Root, Exe, Data string
	car             *Car
	retryWait       time.Duration
	settle          time.Duration
	libRoot         string

	mu     sync.Mutex
	st     State
	pass   string
	info   CarInfo
	view   *SettingsView
	list   *LogList
	job    *Job
	pkgs   []*Package
	pkgsAt time.Time
	seen   time.Time
	token  string
	tun    *Tunnel
	used   time.Time // when the tunnel was last needed
	tunMu  sync.Mutex
}

func (a *App) setInfo(i CarInfo)       { a.mu.Lock(); a.info = i; a.mu.Unlock() }
func (a *App) setView(v *SettingsView) { a.mu.Lock(); a.view = v; a.mu.Unlock() }
func (a *App) setLogs(l *LogList)      { a.mu.Lock(); a.list = l; a.mu.Unlock() }
func (a *App) logs() *LogList          { a.mu.Lock(); defer a.mu.Unlock(); return a.list }

// packages reads the folders again only after a while: each one is hashed whole.
func (a *App) packages() []*Package {
	a.mu.Lock()
	defer a.mu.Unlock()
	if a.pkgs == nil || time.Since(a.pkgsAt) > time.Minute {
		a.pkgs, a.pkgsAt = listPackages(a.Root), time.Now()
	}
	return a.pkgs
}

func newApp(root, exe string) *App {
	a := &App{Root: root, Exe: exe, Data: filepath.Join(root, "wgrywarka-dane"), retryWait: 5 * time.Second, settle: 20 * time.Second, seen: time.Now()}
	os.MkdirAll(a.Data, 0o755)
	a.car = &Car{app: a, P: carPaths("")}
	if b, err := os.ReadFile(filepath.Join(a.Data, "stan.json")); err == nil {
		json.Unmarshal(b, &a.st)
	}
	a.loadTunnel()
	return a
}

func (a *App) save() error {
	a.mu.Lock()
	b, _ := json.MarshalIndent(a.st, "", " ")
	a.mu.Unlock()
	return os.WriteFile(filepath.Join(a.Data, "stan.json"), b, 0o600)
}

// ---- keys

func (a *App) keyPath() string {
	a.mu.Lock()
	defer a.mu.Unlock()
	if a.st.Key != "" {
		return a.st.Key
	}
	return filepath.Join(a.Root, "car-link", "id_ed25519_car")
}

var errPass = Msg("Klucz jest chroniony hasłem. Wpisz je u góry okna.")

func (a *App) signer() (ssh.Signer, error) {
	b, err := os.ReadFile(a.keyPath())
	if err != nil {
		return nil, msgf("Nie ma klucza SSH: %s. W zakładce Klucz możesz zrobić nowy.", a.keyPath())
	}
	s, err := ssh.ParsePrivateKey(b)
	var need *ssh.PassphraseMissingError
	if errors.As(err, &need) {
		a.mu.Lock()
		pass := a.pass
		a.mu.Unlock()
		if pass == "" {
			return nil, errPass
		}
		if s, err = ssh.ParsePrivateKeyWithPassphrase(b, []byte(pass)); err != nil {
			a.mu.Lock()
			a.pass = ""
			a.mu.Unlock()
			return nil, Msg("Hasło do klucza jest złe.")
		}
		return s, nil
	}
	if err != nil {
		return nil, msgf("Nie mogę odczytać klucza %s.", a.keyPath())
	}
	return s, nil
}

func (a *App) keyLocked() bool {
	b, err := os.ReadFile(a.keyPath())
	if err != nil {
		return false
	}
	_, err = ssh.ParsePrivateKey(b)
	var need *ssh.PassphraseMissingError
	return errors.As(err, &need)
}

func (a *App) publicKey() string {
	b, err := os.ReadFile(a.keyPath() + ".pub")
	if err != nil {
		return ""
	}
	return strings.TrimSpace(string(b))
}

// newKey makes this program's own key. With a password nobody can use the file alone, not even Claude on this PC.
func (a *App) newKey(pass string) error {
	if len(pass) < 8 {
		return Msg("Hasło musi mieć co najmniej 8 znaków.")
	}
	pub, priv, err := ed25519.GenerateKey(rand.Reader)
	if err != nil {
		return err
	}
	block, err := ssh.MarshalPrivateKeyWithPassphrase(priv, "nbt-wgrywarka", []byte(pass))
	if err != nil {
		return err
	}
	sp, err := ssh.NewPublicKey(pub)
	if err != nil {
		return err
	}
	path := filepath.Join(a.Data, "klucz-"+stamp())
	line := strings.TrimSpace(string(ssh.MarshalAuthorizedKey(sp))) + " nbt-wgrywarka\n"
	if err := os.WriteFile(path, pem.EncodeToMemory(block), 0o600); err != nil {
		return err
	}
	if err := os.WriteFile(path+".pub", []byte(line), 0o644); err != nil {
		return err
	}
	a.car.Close()
	a.mu.Lock()
	a.st.Key, a.pass, a.info = path, pass, CarInfo{}
	a.mu.Unlock()
	return a.save()
}

// knownKeys: which host keys are this car's. Those of the car-link scripts count too.
func (a *App) knownKeys(car string) []ssh.PublicKey {
	a.mu.Lock()
	lines := append([]string{}, a.st.G31...)
	if car == "x4" {
		lines = append([]string{}, a.st.X4...)
	}
	a.mu.Unlock()
	var out []ssh.PublicKey
	for _, l := range lines {
		if k, _, _, _, err := ssh.ParseAuthorizedKey([]byte(l)); err == nil {
			out = append(out, k)
		}
	}
	dir := map[string]string{"g31": "car-link", "x4": "car-link-x4"}[car]
	files, _ := filepath.Glob(filepath.Join(a.Root, dir, "*known_hosts*"))
	for _, f := range files {
		b, _ := os.ReadFile(f)
		for len(b) > 0 {
			_, _, k, _, rest, err := ssh.ParseKnownHosts(b)
			if err != nil {
				break
			}
			out = append(out, k)
			b = rest
		}
	}
	return out
}

func (a *App) isKnown(car string, k ssh.PublicKey) bool {
	if k == nil {
		return false
	}
	for _, x := range a.knownKeys(car) {
		if string(x.Marshal()) == string(k.Marshal()) {
			return true
		}
	}
	return false
}

// trustG31: Damian says that the car on the line is the G31.
func (a *App) trustG31() error {
	i, err := a.car.Info()
	if err != nil {
		return err
	}
	a.car.mu.Lock()
	k := a.car.key
	a.car.mu.Unlock()
	if i.Car == "x4" || a.isKnown("x4", k) {
		return Msg("To jest X4, a nie G31.")
	}
	a.mu.Lock()
	a.st.G31 = append(a.st.G31, strings.TrimSpace(string(ssh.MarshalAuthorizedKey(k))))
	a.mu.Unlock()
	if err := a.save(); err != nil {
		return err
	}
	if i, err = a.car.Info(); err == nil {
		a.setInfo(i)
	}
	return err
}

// ---- jobs

func (a *App) start(title string, f func(*Job) error) error {
	j := newJob(title)
	a.mu.Lock()
	if a.job != nil {
		a.job.mu.Lock()
		running := a.job.State == "run"
		a.job.mu.Unlock()
		if running {
			a.mu.Unlock()
			return Msg("Poczekaj, aż skończy się poprzednie zadanie.")
		}
	}
	free, ok := lockFile(filepath.Join(a.Data, "zajete"))
	if !ok {
		a.mu.Unlock()
		return Msg("Druga otwarta Wgrywarka właśnie coś robi. Poczekaj, aż skończy, albo zamknij jej okno.")
	}
	a.job = j
	a.mu.Unlock()
	go func() {
		runtime.LockOSThread() // never unlocked: what stayAwake asks for ends with the thread
		stayAwake()
		defer free()
		defer func() {
			if r := recover(); r != nil {
				j.finish(fmt.Errorf("%v", r))
			}
		}()
		err := f(j)
		free() // before the window may start the next job
		j.finish(err)
		a.mu.Lock()
		defer a.mu.Unlock()
		a.used = time.Now()
		if !a.car.connected() {
			a.info.Connected = false
		}
	}()
	return nil
}

func (a *App) running() bool {
	a.mu.Lock()
	j := a.job
	a.mu.Unlock()
	if j == nil {
		return false
	}
	j.mu.Lock()
	defer j.mu.Unlock()
	return j.State == "run"
}

func (a *App) connect(j *Job) error {
	j.step("Łączę się z autem przez telefon")
	if err := a.car.Connect(); err != nil {
		return err
	}
	j.step("Sprawdzam, które to auto")
	i, err := a.car.Info()
	if err != nil {
		return err
	}
	a.setInfo(i)
	j.setResult("Połączone.")
	return nil
}

func (a *App) disconnect() {
	a.car.Close()
	a.stopTunnel()
	a.mu.Lock()
	a.info = CarInfo{}
	a.mu.Unlock()
}

// closeQuiet: a forgotten window must not keep a way into the car open over the internet.
func (a *App) closeQuiet() {
	a.mu.Lock()
	quiet := a.tun != nil && time.Since(a.used) > tunnelQuiet
	a.mu.Unlock()
	if quiet && !a.running() {
		log.Printf("tunnel closed: not used for %v", tunnelQuiet)
		a.disconnect()
	}
}

type Backup struct {
	Name     string `json:"name"`
	Dir      string `json:"dir"`
	Made     string `json:"made"`
	Was      string `json:"was"`
	Complete bool   `json:"complete"`
}

func (a *App) backups() []Backup {
	out := []Backup{}
	es, _ := os.ReadDir(filepath.Join(a.Data, "kopie"))
	for i := len(es) - 1; i >= 0; i-- {
		d := filepath.Join(a.Data, "kopie", es[i].Name())
		var m manifest
		if b, err := os.ReadFile(filepath.Join(d, manifestName)); err != nil || json.Unmarshal(b, &m) != nil {
			continue
		}
		full := true
		for _, n := range m.Absent {
			if fd, ok := fileDef(n); ok && !fd.Optional {
				full = false
			}
		}
		out = append(out, Backup{es[i].Name(), d, m.Made, m.Was, full})
	}
	return out
}

// ---- the window's side

type request struct {
	Dir, From, Name, Pass string
	Server, Token, Code   string
	Remember              bool
	Set                   map[string]string
	Conf                  *string
	Kinds                 map[string]bool
	All, Empty, Yes       bool
	Tail, Asked           int
}

func (a *App) do(what string, r request) (any, error) {
	switch what {
	case "state":
		a.mu.Lock()
		a.seen = time.Now()
		info, view, list, job := a.info, a.view, a.list, a.job
		pass := a.pass != ""
		way := map[string]any{"on": a.st.Route == "tunnel", "alive": a.tun.alive(), "server": a.st.Server, "haveToken": a.token != "",
			"kept": a.st.Token != "", "canRemember": canRemember}
		a.mu.Unlock()
		info.Connected = info.Connected && a.car.connected()
		var jb json.RawMessage = []byte("null")
		if job != nil {
			job.mu.Lock()
			jb = toJSON(job)
			job.mu.Unlock()
		}
		return map[string]any{"version": version, "root": a.Root, "info": info, "settings": view, "logs": list, "job": jb,
			"needPass": a.keyLocked() && !pass, "tunnel": way, "locked": a.keyLocked(), "key": a.publicKey(), "keyPath": a.keyPath()}, nil
	case "packages":
		rings, err := a.newestRings()
		bad := ""
		if err != nil {
			bad = err.Error()
		}
		return map[string]any{"packages": a.packages(), "backups": a.backups(), "settings": a.settingsCopies(), "pulled": a.pulled(), "rings": rings, "ringsBad": bad}, nil
	case "refresh":
		a.mu.Lock()
		a.pkgs = nil
		a.mu.Unlock()
		return a.do("packages", r)
	case "sticks":
		return sticks(), nil
	case "check":
		return loadPackage(r.Dir), nil
	case "pick":
		return pickFolder(a.Root), nil
	case "open":
		return nil, openFolder(r.Dir, a.Root)
	case "pass":
		a.mu.Lock()
		a.pass = r.Pass
		a.mu.Unlock()
		_, err := a.signer()
		return nil, err
	case "newkey":
		if a.running() {
			return nil, Msg("Poczekaj, aż skończy się poprzednie zadanie.")
		}
		return nil, a.newKey(r.Pass)
	case "answer", "cancel":
		a.mu.Lock()
		j := a.job
		a.mu.Unlock()
		if j == nil {
			return nil, nil
		}
		j.mu.Lock()
		defer j.mu.Unlock()
		if what == "cancel" {
			if j.Busy {
				return nil, Msg("Teraz nie można przerwać: pliki są właśnie podmieniane.")
			}
			j.cancel = true
			r.Yes = false
		}
		if j.Question != "" && (what == "cancel" || r.Asked == j.Asked) {
			j.Question = "" // one answer each
			select {
			case j.answer <- r.Yes:
			default:
			}
		}
		return nil, nil
	case "route": // cable or tunnel
		if a.running() {
			return nil, Msg("Poczekaj, aż skończy się poprzednie zadanie.")
		}
		a.disconnect()
		a.mu.Lock()
		a.st.Route = ""
		if r.Name == "tunnel" {
			a.st.Route = "tunnel"
		}
		a.mu.Unlock()
		return nil, a.save()
	case "disconnect":
		if a.running() {
			return nil, Msg("Poczekaj, aż skończy się poprzednie zadanie.")
		}
		a.disconnect()
		return nil, nil
	case "tunnel":
		if a.running() { // a job waits for this code
			if !a.byTunnel() || a.tunnel().alive() {
				return nil, Msg("Poczekaj, aż skończy się poprzednie zadanie.")
			}
			return nil, a.startTunnel(r.Code)
		}
		if _, err := cleanCode(r.Code); err != nil {
			return nil, err
		}
		if err := a.setTunnel(r.Server, r.Token, r.Remember); err != nil {
			return nil, err
		}
		return nil, a.start("Połączenie", func(j *Job) error {
			j.step("Otwieram tunel do telefonu")
			if err := a.startTunnel(r.Code); err != nil {
				return err
			}
			return a.connect(j)
		})
	case "connect":
		return nil, a.start("Połączenie", a.connect)
	case "trust":
		return nil, a.start("Rozpoznanie auta", func(j *Job) error {
			j.step("Zapamiętuję G31")
			if err := a.trustG31(); err != nil {
				return err
			}
			j.setResult("Zapamiętane: to jest Twój G31.")
			return nil
		})
	case "install":
		return nil, a.start("Wgrywanie "+filepath.Base(r.Dir), func(j *Job) error { return a.install(j, r.Dir) })
	case "verify":
		return nil, a.start("Sprawdzanie", func(j *Job) error { return a.verify(j, r.Dir) })
	case "rings":
		return nil, a.start("Baza rond", a.updateRings)
	case "share":
		return nil, a.start("Logi do wysłania", func(j *Job) error { return a.share(j, r.Name) })
	case "loglist":
		return nil, a.start("Szukanie logów", func(j *Job) error { return a.listLogs(j, r.From) })
	case "pull":
		return nil, a.start("Zgrywanie logów", func(j *Job) error { return a.pullLogs(j, r.Kinds, r.All, r.Tail, r.Empty) })
	case "settings":
		return nil, a.start("Ustawienia", a.loadSettings)
	case "save":
		return nil, a.start("Zapis ustawień", func(j *Job) error { return a.changeSettings(j, r.Set, r.Conf) })
	case "restore":
		return nil, a.start("Przywracanie ustawień", func(j *Job) error { return a.restoreSettings(j, r.Name) })
	}
	return nil, errors.New("unknown request")
}

// handler answers only this PC's own window: the right Host, and the token that only that page was given.
func (a *App) handler(token, host string) http.Handler {
	return http.HandlerFunc(func(w http.ResponseWriter, q *http.Request) {
		same := func(s string) bool { return subtle.ConstantTimeCompare([]byte(s), []byte(token)) == 1 }
		if q.Host != host {
			http.Error(w, "wrong host", http.StatusForbidden)
			return
		}
		w.Header().Set("Cache-Control", "no-store")
		w.Header().Set("Referrer-Policy", "no-referrer")
		w.Header().Set("Content-Security-Policy", "default-src 'none'; style-src 'unsafe-inline'; script-src 'unsafe-inline'; connect-src 'self'; frame-ancestors 'none'")
		if q.Method == http.MethodGet && q.URL.Path == "/" {
			if !same(q.URL.Query().Get("t")) {
				http.Error(w, "Otwórz okno, uruchamiając program.", http.StatusForbidden)
				return
			}
			w.Header().Set("Content-Type", "text/html; charset=utf-8")
			io.WriteString(w, strings.ReplaceAll(page, "@TOKEN@", token))
			return
		}
		what, ok := strings.CutPrefix(q.URL.Path, "/api/")
		if q.Method != http.MethodPost || !ok || !same(q.Header.Get("X-Token")) {
			http.Error(w, "no", http.StatusForbidden)
			return
		}
		var r request
		if err := json.NewDecoder(io.LimitReader(q.Body, 1<<20)).Decode(&r); err != nil {
			http.Error(w, "bad request", http.StatusBadRequest)
			return
		}
		out, err := a.do(what, r)
		w.Header().Set("Content-Type", "application/json")
		if err != nil {
			w.WriteHeader(http.StatusConflict)
			e := errorFor(err.Error())
			out = map[string]string{"error": err.Error(), "code": e.code, "next": e.next}
		}
		w.Write(toJSON(out))
	})
}

func pickFolder(root string) string {
	if filepath.Separator != '\\' {
		return ""
	}
	c := exec.Command("powershell.exe", "-NoProfile", "-STA", "-Command", `[Console]::OutputEncoding=[Text.Encoding]::UTF8
Add-Type -AssemblyName System.Windows.Forms
$d=New-Object Windows.Forms.FolderBrowserDialog
$d.Description='Wybierz folder'
$d.SelectedPath=$env:NBT_START
$f=New-Object Windows.Forms.Form -Property @{TopMost=$true}
if($d.ShowDialog($f) -eq 'OK'){$d.SelectedPath}`)
	c.Env = append(os.Environ(), "NBT_START="+root)
	hideWindow(c)
	b, _ := c.Output()
	return strings.TrimSpace(string(b))
}

func openFolder(dir, root string) error {
	rel, err := filepath.Rel(root, dir)
	if st, e := os.Stat(dir); err != nil || !filepath.IsLocal(rel) || e != nil || !st.IsDir() {
		return Msg("Nie ma takiego folderu.")
	}
	if filepath.Separator != '\\' {
		return nil
	}
	return exec.Command("explorer.exe", dir).Start()
}

func openWindow(url string) {
	if filepath.Separator != '\\' {
		return
	}
	for _, v := range []string{"ProgramFiles(x86)", "ProgramFiles", "LocalAppData"} {
		for _, p := range []string{`Microsoft\Edge\Application\msedge.exe`, `Google\Chrome\Application\chrome.exe`} {
			if d := os.Getenv(v); d != "" {
				if exec.Command(filepath.Join(d, p), "--app="+url, "--window-size=1080,860").Start() == nil {
					return
				}
			}
		}
	}
	exec.Command("rundll32", "url.dll,FileProtocolHandler", url).Start()
}

// findRoot: the folder with the packages: this program's own or one above it.
func findRoot(exe string) string {
	for d := exe; ; d = filepath.Dir(d) {
		if m, _ := filepath.Glob(filepath.Join(d, "binaries-*")); len(m) > 0 {
			return d
		}
		if st, err := os.Stat(filepath.Join(d, "car-link")); err == nil && st.IsDir() {
			return d
		}
		if filepath.Dir(d) == d {
			return exe
		}
	}
}

func main() {
	root := flag.String("folder", "", "folder with binaries-* and car-link (default: found from this program's place)")
	mock := flag.String("mock", "", "for tests: host:port of an SSH server instead of the phone")
	mockRoot := flag.String("mock-root", "", "for tests: folder that stands for the car's /")
	quiet := flag.Bool("no-window", false, "print the address instead of opening the window")
	flag.Parse()
	exe, _ := os.Executable()
	exe = filepath.Dir(exe)
	if *root == "" {
		*root = findRoot(exe)
	}
	a := newApp(*root, exe)
	if f, err := os.OpenFile(filepath.Join(a.Data, "dziennik.txt"), os.O_APPEND|os.O_CREATE|os.O_WRONLY, 0o644); err == nil {
		log.SetOutput(f)
	}
	if *mock != "" {
		a.car.dialAddr, a.car.P, a.libRoot = *mock, carPaths(*mockRoot), *mockRoot
	}
	l, err := net.Listen("tcp", "127.0.0.1:0")
	if err != nil {
		log.Fatal(err)
	}
	b := make([]byte, 24)
	rand.Read(b)
	token := hex.EncodeToString(b)
	url := fmt.Sprintf("http://%s/?t=%s", l.Addr(), token)
	if *quiet {
		fmt.Println(url)
	} else {
		openWindow(url)
	}
	go func() { // ends some minutes after the window is gone; a minimised window still asks once a minute
		for {
			time.Sleep(20 * time.Second)
			a.mu.Lock()
			idle := time.Since(a.seen) > 5*time.Minute
			a.mu.Unlock()
			if idle && !a.running() {
				a.disconnect()
				os.Exit(0)
			}
			a.closeQuiet()
		}
	}()
	log.Printf("start %s, folder %s", version, a.Root)
	log.Fatal(http.Serve(l, a.handler(token, l.Addr().String())))
}
