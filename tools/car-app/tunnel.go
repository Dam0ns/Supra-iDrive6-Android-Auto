// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0

package main

// The other way to the phone, without a cable: nbt-relay-client.exe -> Damian's relay server -> the app on the phone ->
// NBTApps. The client opens a port on this PC only, and SSH goes through it from end to end, so the car's host key and our
// key are checked as over the cable. One code from the phone makes one tunnel: after a drop there is no way back without
// a new code, so this program never starts the client again by itself.

import (
	"bufio"
	"encoding/base64"
	"io"
	"log"
	"net/url"
	"os"
	"os/exec"
	"path/filepath"
	"regexp"
	"strings"
	"time"
)

const (
	clientName  = "nbt-relay-client.exe"
	codeWait    = 30 * time.Minute // how long a job waits for a new code
	tunnelQuiet = 30 * time.Minute // without a job: the tunnel is closed, as the phone does by itself
)

var errCode = Msg("Tunel do telefonu nie działa. Połącz się w aplikacji na telefonie i wpisz kod u góry okna.")

type Tunnel struct {
	addr string // the end on this PC
	cmd  *exec.Cmd
	done chan struct{} // closed when the client has ended
}

func (t *Tunnel) alive() bool {
	if t == nil {
		return false
	}
	select {
	case <-t.done:
		return false
	default:
		return true
	}
}

func (t *Tunnel) stop() {
	if t != nil {
		t.cmd.Process.Kill()
		<-t.done
	}
}

func (a *App) byTunnel() bool { a.mu.Lock(); defer a.mu.Unlock(); return a.st.Route == "tunnel" }

func (a *App) tunnel() *Tunnel { a.mu.Lock(); defer a.mu.Unlock(); return a.tun }

func (a *App) stopTunnel() {
	a.mu.Lock()
	t := a.tun
	a.tun = nil
	a.mu.Unlock()
	t.stop()
}

func (a *App) clientPath() (string, error) {
	for _, d := range []string{a.Exe, a.Root, filepath.Join(a.Root, "tunel")} {
		p := filepath.Join(d, clientName)
		if st, err := os.Stat(p); err == nil && !st.IsDir() {
			return p, nil
		}
	}
	return "", msgf("Nie mam programu %s. Połóż go obok Wgrywarki, w folderze %s.", clientName, a.Exe)
}

// serverURL accepts what Damian may type. The token goes over it, so only an encrypted address will do.
func serverURL(s string) (string, error) {
	s = strings.TrimSpace(s)
	if !strings.Contains(s, "://") {
		s = "wss://" + s
	}
	u, err := url.Parse(s)
	if err != nil || u.Hostname() == "" || u.User != nil || u.RawQuery != "" {
		return "", Msg("To nie jest adres serwera. Przykład: wss://moja-domena.duckdns.org:8443")
	}
	switch u.Scheme {
	case "https":
		u.Scheme = "wss"
	case "wss":
	default:
		return "", Msg("Adres serwera musi zaczynać się od wss://, bo inaczej token szedłby otwartym tekstem.")
	}
	return strings.TrimRight(u.String(), "/"), nil
}

func cleanCode(s string) (string, error) {
	var d []byte
	for _, c := range []byte(s) {
		switch {
		case c >= '0' && c <= '9':
			d = append(d, c)
		case c != ' ' && c != '-':
			return "", Msg("Kod z telefonu to 6 cyfr.")
		}
	}
	if len(d) != 6 {
		return "", Msg("Kod z telefonu to 6 cyfr.")
	}
	return string(d), nil
}

// setTunnel takes the server and token typed in the window; an empty one means the one already known.
func (a *App) setTunnel(server, token string, remember bool) error {
	a.mu.Lock()
	if server == "" {
		server = a.st.Server
	}
	if token = strings.TrimSpace(token); token == "" {
		token = a.token
	}
	a.mu.Unlock()
	if server == "" {
		return Msg("Wpisz adres serwera.")
	}
	server, err := serverURL(server)
	if err != nil {
		return err
	}
	if token == "" {
		return Msg("Wpisz token serwera.")
	}
	kept := ""
	if remember {
		b, err := protect([]byte(token))
		if err != nil {
			log.Printf("token not kept: %v", err)
		} else {
			kept = base64.StdEncoding.EncodeToString(b)
		}
	}
	a.mu.Lock()
	a.st.Route, a.st.Server, a.st.Token, a.token = "tunnel", server, kept, token
	a.mu.Unlock()
	return a.save()
}

// loadTunnel: the token kept for this Windows user, else what the client itself would take from the environment.
func (a *App) loadTunnel() {
	if b, err := base64.StdEncoding.DecodeString(a.st.Token); err == nil && len(b) > 0 {
		if t, err := unprotect(b); err == nil {
			a.token = string(t)
		}
	}
	if a.token == "" {
		a.token = os.Getenv("NBT_RELAY_TOKEN")
	}
	if a.st.Server == "" {
		a.st.Server, _ = serverURL(os.Getenv("NBT_RELAY_URL"))
	}
}

var pairedRe = regexp.MustCompile(`paired! forwarding (127\.0\.0\.1:\d+)`)

// startTunnel runs the client with a new code and waits until its port is open.
func (a *App) startTunnel(code string) error {
	a.tunMu.Lock()
	defer a.tunMu.Unlock()
	code, err := cleanCode(code)
	if err != nil {
		return err
	}
	path, err := a.clientPath()
	if err != nil {
		return err
	}
	a.car.Close()
	a.stopTunnel()
	a.mu.Lock()
	server, token := a.st.Server, a.token
	a.mu.Unlock()
	cmd := exec.Command(path, "--listen", "127.0.0.1:0")
	hideWindow(cmd)
	for _, e := range os.Environ() {
		if !strings.HasPrefix(strings.ToUpper(e), "NBT_RELAY_") {
			cmd.Env = append(cmd.Env, e)
		}
	}
	// Not on the command line, which other programs can read.
	cmd.Env = append(cmd.Env, "NBT_RELAY_URL="+server, "NBT_RELAY_TOKEN="+token)
	cmd.Stdin = strings.NewReader(code + "\n")
	out, err := cmd.StderrPipe()
	if err != nil {
		return err
	}
	if err := cmd.Start(); err != nil {
		return msgf("Nie mogę uruchomić %s: %v", path, err)
	}
	dieWithUs(cmd)
	host := server
	if u, err := url.Parse(server); err == nil {
		host = u.Hostname()
	}
	hide := strings.NewReplacer(token, "TOKEN", code, "KOD", code[:3]+"-"+code[3:], "KOD", server, "SERWER", host, "SERWER")
	t := &Tunnel{cmd: cmd, done: make(chan struct{})}
	ready := make(chan string, 1)
	last := ""
	go func() {
		r := bufio.NewScanner(out)
		for r.Scan() {
			if m := pairedRe.FindStringSubmatch(r.Text()); m != nil {
				ready <- m[1]
			}
			last = hide.Replace(r.Text())
			log.Printf("tunnel: %s", last)
		}
		io.Copy(io.Discard, out)
		cmd.Wait()
		close(t.done)
	}()
	select {
	case t.addr = <-ready:
	case <-t.done:
		return tunnelMsg(last)
	case <-time.After(45 * time.Second):
		t.stop()
		return Msg("Serwer nie odpowiada. Sprawdź internet i czy serwer działa.")
	}
	a.mu.Lock()
	a.tun, a.used = t, time.Now()
	a.mu.Unlock()
	return nil
}

func tunnelMsg(s string) error {
	has := func(x ...string) bool {
		for _, y := range x {
			if strings.Contains(s, y) {
				return true
			}
		}
		return false
	}
	switch {
	case has("pairing rejected"):
		return Msg("Serwer nie przyjął kodu. Kod działa raz i tylko 5 minut, więc połącz się w telefonie jeszcze raz i wpisz nowy.")
	case has("(401"), has("(403"):
		return Msg("Serwer odrzucił token. Wpisz ten sam, który jest na serwerze i w telefonie.")
	case has("(429"):
		return Msg("Za dużo złych kodów. Odczekaj 5 minut i weź nowy kod z telefonu.")
	case has("x509", "certificate", "tls:"):
		return Msg("Certyfikat serwera się nie zgadza, więc nie wysłałem tokenu. Sprawdź adres i certyfikat na serwerze.")
	case has("handshake failed"):
		return Msg("Pod tym adresem odpowiada coś innego niż serwer tunelu. Sprawdź adres i port.")
	case has("dial failed"):
		return Msg("Nie mogę połączyć się z serwerem. Sprawdź internet, adres i port.")
	}
	return msgf("Tunel się nie otworzył: %s", s)
}
