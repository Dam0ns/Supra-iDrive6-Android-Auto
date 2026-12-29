// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0

package main

// The settings of our Android Auto in the car. A checkbox of the iDrive app is a file that exists or not; the HUD's keys go
// into hud-menu.conf, the file the iDrive pages write, which is read on top of hud-vector.conf once a second.

import (
	"bytes"
	"encoding/json"
	"fmt"
	"os"
	"path/filepath"
	"regexp"
	"sort"
	"strconv"
	"strings"
	"time"
)

type Option struct {
	Key     string      `json:"key"`
	Kind    string      `json:"kind"` // flag, bool, choice, num, map
	Group   string      `json:"group"`
	Label   string      `json:"label"`
	Help    string      `json:"help"`
	Default string      `json:"default"`
	Choices [][2]string `json:"choices,omitempty"`
	Min     int         `json:"min"`
	Max     int         `json:"max"`
	Start   bool        `json:"start"` // counts from the next start of Android Auto
	Value   string      `json:"value"`
	From    string      `json:"from"` // what the value comes from: menu, plik, domyślne, ręcznie
}

const (
	gTest  = "Logi i jazda testowa"
	gHud   = "Wygląd HUD"
	gRoad  = "Alerty Yanosika"
	gCar   = "Dane auta i długa trasa"
	gAuto  = "Android Auto"
	onOff  = "bool"
	flagK  = "flag"
	numK   = "num"
	choice = "choice"
)

var options = []Option{
	{Key: "usblog", Kind: flagK, Group: gTest, Label: "Zapisuj logi na pendrive", Default: "off"},
	{Key: "frames", Kind: onOff, Group: gTest, Label: "Zapisuj obrazy mapy na pendrive", Help: "Działa tylko, gdy „HUD rysowany w całości” jest wyłączony. Najwyżej 300 obrazów.", Default: "off"},
	{Key: "most-log", Kind: flagK, Group: gTest, Label: "Zapisuj ruch MOST w logu", Default: "off"},
	{Key: "cds-log", Kind: flagK, Group: gTest, Label: "Zapisuj dodatkowe dane auta (test)", Default: "off"},
	{Key: "debug", Kind: onOff, Group: gTest, Label: "Surowe dane nawigacji na HUD", Default: "off"},
	{Key: "remote", Kind: onOff, Group: gTest, Label: "Sterowanie HUD-em przez SSH", Help: "Tylko w wersji debugowej i tylko na P.", Default: "off"},
	{Key: "no-log", Kind: flagK, Group: gTest, Label: "Wyłącz wszystkie logi", Help: "Z tą opcją po jeździe nie będzie czego sprawdzać.", Default: "off", Start: true},

	{Key: "hud-beta", Kind: flagK, Group: gHud, Label: "Nowy HUD (beta)", Default: "off"},
	{Key: "kombi-video", Kind: "map", Group: gHud, Label: "Mapa na HUD i zegarach", Default: "0", Choices: [][2]string{{"0", "wyłączona"}, {"g30", "G30 (Twoje auto)"}, {"auto", "automatycznie"}}},
	{Key: "vector", Kind: onOff, Group: gHud, Label: "HUD rysowany w całości", Default: "off"},
	{Key: "layout", Kind: choice, Group: gHud, Label: "Układ", Help: "Tylko w wersji debugowej.", Default: "2", Choices: [][2]string{{"0", "0: jak dawniej"}, {"1", "1: niżej, te same rozmiary"}, {"2", "2: niżej, większy manewr"}, {"3", "3: niżej, więcej odstępu"}}},
	{Key: "lanes_bmw", Kind: onOff, Group: gHud, Label: "Pasy pod pomarańczową linią (test)", Help: "Tylko w wersji debugowej.", Default: "off"},
	{Key: "roundabout", Kind: choice, Group: gHud, Label: "Ikona ronda", Default: "color", Choices: [][2]string{{"color", "z telefonu, droga na pomarańczowo"}, {"phone", "z telefonu, cała biała"}, {"drawn", "narysowana przez nas"}}},
	{Key: "osm_rings", Kind: choice, Group: gHud, Label: "Ronda z mapy", Help: "Prawdziwy kształt i zjazdy ronda. Potrzebuje bazy rond i wersji debugowej.", Default: "on", Choices: [][2]string{{"on", "pokazuj na HUD"}, {"check", "tylko zapisuj w logu"}, {"off", "wyłączone"}}},
	{Key: "night", Kind: choice, Group: gHud, Label: "Kolory: dzień / noc", Help: "W nocy ciepły bursztyn zamiast bieli. Potrzebuje nowszej wersji debugowej.", Default: "auto", Choices: [][2]string{{"auto", "jak auto"}, {"day", "zawsze dzień"}, {"night", "zawsze noc"}}},
	{Key: "icon", Kind: numK, Group: gHud, Label: "Wielkość manewru, %", Default: "100", Min: 50, Max: 120},
	{Key: "text", Kind: numK, Group: gHud, Label: "Wielkość nazwy drogi, %", Default: "100", Min: 50, Max: 150},
	{Key: "line", Kind: numK, Group: gHud, Label: "Grubość linii, %", Default: "100", Min: 50, Max: 200},
	{Key: "road_y", Kind: numK, Group: gHud, Label: "Wysokość nazwy drogi", Help: "90 to wysoko, 152 nisko.", Default: "118", Min: 90, Max: 152},
	{Key: "lanes", Kind: onOff, Group: gHud, Label: "Pasy ruchu", Default: "on"},
	{Key: "bar", Kind: onOff, Group: gHud, Label: "Pasek zbliżania", Default: "on"},
	{Key: "route", Kind: onOff, Group: gHud, Label: "Reszta trasy, gdy daleko do manewru", Default: "on"},
	{Key: "eta", Kind: onOff, Group: gHud, Label: "Pozostały czas w kolorze ruchu", Default: "on"},
	{Key: "next", Kind: onOff, Group: gHud, Label: "Następny manewr", Default: "on"},
	{Key: "shields", Kind: onOff, Group: gHud, Label: "Numery dróg jako tablice", Default: "on"},
	{Key: "exit_number", Kind: onOff, Group: gHud, Label: "Numer zjazdu z ronda", Default: "on"},
	{Key: "comma", Kind: onOff, Group: gHud, Label: "Przecinek w odległościach", Default: "off"},

	{Key: "alerts", Kind: onOff, Group: gRoad, Label: "Alerty na HUD", Default: "off"},
	{Key: "alert_colour", Kind: onOff, Group: gRoad, Label: "Kolor zależny od prędkości", Default: "on"},
	{Key: "alert_hint", Kind: onOff, Group: gRoad, Label: "Podpowiedź na odcinkowym pomiarze", Default: "on"},
	{Key: "alert_amber", Kind: numK, Group: gRoad, Label: "Pomarańczowy od, km/h ponad limit", Default: "0", Max: 30},
	{Key: "alert_red", Kind: numK, Group: gRoad, Label: "Czerwony od, km/h ponad limit", Default: "10", Min: 1, Max: 60},
	{Key: "alert_car", Kind: onOff, Group: gRoad, Label: "Opis nieoznakowanego auta", Default: "on"},
	{Key: "alert_age", Kind: onOff, Group: gRoad, Label: "Wiek zgłoszenia", Default: "on"},
	{Key: "alert_dim", Kind: onOff, Group: gRoad, Label: "Przygaszaj stare zgłoszenia", Default: "on"},
	{Key: "alert_passed_m", Kind: numK, Group: gRoad, Label: "Chowaj miniony alert po, m", Help: "0: nigdy.", Default: "50", Max: 5000},

	{Key: "warmup", Kind: onOff, Group: gCar, Label: "Kropka rozgrzewania", Default: "on"},
	{Key: "dpf", Kind: onOff, Group: gCar, Label: "Wypalanie DPF", Default: "on"},
	{Key: "cruise_km", Kind: numK, Group: gCar, Label: "Karta długiej trasy od, km do manewru", Help: "0: nigdy.", Default: "20", Max: 200},
	{Key: "cruise_when", Kind: choice, Group: gCar, Label: "Kiedy karta długiej trasy", Default: "auto", Choices: [][2]string{{"auto", "tylko z powodem"}, {"always", "zawsze"}}},
	{Key: "cruise_ice", Kind: onOff, Group: gCar, Label: "3°C i mniej to też powód", Default: "on"},
	{Key: "idle", Kind: choice, Group: gCar, Label: "HUD bez ustawionego celu", Default: "quiet", Choices: [][2]string{{"quiet", "pusty"}, {"info", "stałe informacje"}, {"map", "mapa z telefonu"}}},
	{Key: "idle_track", Kind: onOff, Group: gCar, Label: "Bez celu: tytuł utworu", Default: "on"},
	{Key: "idle_ice", Kind: onOff, Group: gCar, Label: "Bez celu: ostrzeżenie o 3°C i mniej", Default: "on"},
	{Key: "kombi-temps", Kind: flagK, Group: gCar, Label: "Karta temperatur zamiast mapy", Help: "Zasłania mapę, więc obrazy z jazdy nie powstaną.", Default: "off"},
	{Key: "kombi-card-first", Kind: flagK, Group: gCar, Label: "Karta mediów przed nawigacją", Help: "Zasłania mapę, więc obrazy z jazdy nie powstaną.", Default: "off"},

	{Key: "autostart", Kind: flagK, Group: gAuto, Label: "Uruchamiaj razem z autem", Default: "off", Start: true},
	{Key: "menu-idrive", Kind: flagK, Group: gAuto, Label: "Klawisz MENU otwiera iDrive", Default: "off"},
	{Key: "native-audio", Kind: flagK, Group: gAuto, Label: "Dźwięk bez Bluetooth", Default: "off", Start: true},
	{Key: "lci-media", Kind: flagK, Group: gAuto, Label: "Klawisze mediów na kierownicy", Default: "off", Start: true},
	{Key: "phone-gps", Kind: flagK, Group: gAuto, Label: "GPS z telefonu", Default: "off", Start: true},
	{Key: "show-warnings", Kind: flagK, Group: gAuto, Label: "Pokazuj ostrzeżenia iDrive", Default: "off"},
	{Key: "show-drivemode", Kind: flagK, Group: gAuto, Label: "Pokazuj zmianę trybu jazdy", Default: "off"},
	{Key: "gesture-mute", Kind: flagK, Group: gAuto, Label: "Gest dwoma palcami wycisza", Default: "off"},
}

func option(key string) *Option {
	for i := range options {
		if options[i].Key == key {
			return &options[i]
		}
	}
	return nil
}

func (o *Option) valid(v string) bool {
	switch o.Kind {
	case flagK, onOff:
		return v == "on" || v == "off"
	case numK:
		n, err := strconv.Atoi(v)
		return v == "" || err == nil && n >= o.Min && n <= o.Max && strconv.Itoa(n) == v
	}
	for _, c := range o.Choices {
		if c[0] == v {
			return true
		}
	}
	return false
}

// ---- hud-vector.conf / hud-menu.conf

// confLines reads the keys above any [profile].
func confLines(text string) map[string]string {
	m := map[string]string{}
	for _, l := range strings.Split(text, "\n") {
		l = strings.TrimSpace(l)
		if strings.HasPrefix(l, "[") {
			break
		}
		if strings.HasPrefix(l, "#") {
			continue
		}
		if i := strings.Index(l, " #"); i >= 0 && !regexp.MustCompile(`^ #[0-9a-fA-F]`).MatchString(l[i:]) {
			l = l[:i]
		}
		if k, v, ok := strings.Cut(l, "="); ok {
			k, v = strings.TrimSpace(k), strings.TrimSpace(v)
			switch strings.ToLower(v) {
			case "1", "yes", "true":
				if o := option(k); o != nil && o.Kind == onOff {
					v = "on"
				}
			case "0", "no", "false":
				if o := option(k); o != nil && o.Kind == onOff {
					v = "off"
				}
			}
			if k == "cruise_m" {
				if n, err := strconv.Atoi(v); err == nil {
					k, v = "cruise_km", strconv.Itoa(n/1000)
				}
			}
			m[k] = v
		}
	}
	return m
}

// menuPut changes keys in hud-menu.conf's text and leaves every other line. An empty value takes the key out.
// `layout` resets the places set before it, so it stands first.
func menuPut(text string, set map[string]string) (string, error) {
	var out, first []string
	for _, l := range strings.Split(text, "\n") {
		k, _, _ := strings.Cut(l, "=")
		k = strings.TrimSpace(k)
		if _, ours := set[k]; strings.TrimSpace(l) == "" || ours {
			continue
		}
		if k == "layout" {
			first = append(first, l)
		} else {
			out = append(out, l)
		}
	}
	var keys []string
	for k := range set {
		keys = append(keys, k)
	}
	sort.Strings(keys)
	for _, k := range keys {
		if set[k] == "" {
			continue
		}
		if l := k + " = " + set[k]; k == "layout" {
			first = append(first, l)
		} else {
			out = append(out, l)
		}
	}
	all := append(first, out...)
	if len(all) == 0 {
		return "", nil
	}
	s := strings.Join(all, "\n") + "\n"
	if len(s) > 1000 { // the car reads 1024 at most
		return "", msgf("Za dużo ustawień naraz: plik w aucie mieści 1000 znaków.")
	}
	return s, nil
}

// ---- the car's files

type Settings struct {
	Data map[string][]byte // the files at the top of the data dir
	Hand map[string][]byte // ... and of /var/opt/aa
	App  map[string]bool   // flag files made by hand beside the programs

}

// readSettings fetches all small files in one go, each with its size in front.
func (a *App) readSettings() (*Settings, error) {
	p := a.car.P
	var out bytes.Buffer
	err := a.car.exec("sh -s", strings.NewReader(fmt.Sprintf(`
one() { for f in "$1"/* "$1"/.[a-zA-Z]*; do
  [ -f "$f" ] || continue
  set -- "$1" $(ls -l "$f")
  [ "$6" -le 200000 ] || continue
  case "$f" in *.log|*.nbtnew|*/roundabouts.bin*|*/roundabout-ways.bin*) continue ;; esac
  echo "FILE $6 $f"
  cat "$f"
  echo
done; }
one %s
one %s
for f in %s/*; do [ -f "$f" ] && echo "APP $f"; done
echo __END__
`, quote(p.Data), quote(p.Hand), quote(p.App))), &out)
	if err != nil {
		return nil, err
	}
	s, err := parseSettings(out.Bytes(), p)
	if err != nil {
		return nil, msgf("Nie udało się odczytać ustawień z auta. Spróbuj jeszcze raz.")
	}
	return s, nil
}

func parseSettings(b []byte, p Paths) (*Settings, error) {
	s := &Settings{Data: map[string][]byte{}, Hand: map[string][]byte{}, App: map[string]bool{}}
	for {
		l, rest, ok := bytes.Cut(b, []byte("\n"))
		if !ok && len(l) == 0 {
			return nil, fmt.Errorf("no end")
		}
		b = rest
		line := string(l)
		switch {
		case line == "__END__":
			return s, nil
		case strings.HasPrefix(line, "APP "):
			s.App[line[strings.LastIndex(line, "/")+1:]] = true
		case strings.HasPrefix(line, "FILE "):
			num, path, ok := strings.Cut(line[5:], " ")
			n, err := strconv.Atoi(num)
			if !ok || err != nil || n < 0 || n+1 > len(b) || b[n] != '\n' {
				return nil, fmt.Errorf("bad frame at %q", line)
			}
			dir, name := path[:strings.LastIndex(path, "/")], path[strings.LastIndex(path, "/")+1:]
			data := append([]byte{}, b[:n]...)
			b = b[n+1:]
			if dir == p.Data {
				s.Data[name] = data
			} else if dir == p.Hand {
				s.Hand[name] = data
			}
		default:
			return nil, fmt.Errorf("unexpected %q", line)
		}
	}
}

// saveSettings keeps a copy on this PC before anything changes. It may hold a Wi-Fi password: it stays there.
func (a *App) saveSettings(j *Job) (*Settings, error) {
	var s *Settings
	if err := a.linked(j, func() (err error) { s, err = a.readSettings(); return }); err != nil {
		return nil, err
	}
	dir, err := newDir(filepath.Join(a.Data, "ustawienia"))
	if err != nil {
		return nil, err
	}
	for sub, files := range map[string]map[string][]byte{"dane": s.Data, "var-opt-aa": s.Hand} {
		if err := os.MkdirAll(filepath.Join(dir, sub), 0o700); err != nil {
			return nil, err
		}
		for n, b := range files {
			if strings.ContainsAny(n, `\/:*?"<>|`) {
				continue
			}
			f := filepath.Join(dir, sub, n)
			if err := os.WriteFile(f, b, 0o600); err != nil {
				return nil, err
			}
			if back, err := os.ReadFile(f); err != nil || !bytes.Equal(back, b) {
				return nil, msgf("Kopia ustawień na laptopie nie wyszła. Niczego nie zmieniłem w aucie.")
			}
		}
	}
	return s, nil
}

type SettingsView struct {
	Options []Option `json:"options"`
	Conf    string   `json:"conf"`
	Notes   []string `json:"notes"`
	At      string   `json:"at"`
}

var envOver = map[string]string{"NBT_NO_LOG": "no-log", "NBT_KOMBI_HUD_BETA": "hud-beta", "NBT_AUDIO_MODE": "native-audio", "NBT_AUDIO_BT": "native-audio",
	"NBT_LCI_MEDIA": "lci-media", "NBT_PHONE_GPS": "phone-gps", "NBT_KOMBI_TEMPS": "kombi-temps", "NBT_KOMBI_CARD_FIRST": "kombi-card-first",
	"NBT_CLUSTER_SETTING": "kombi-video", "NBT_G30_CLUSTER_SETTING": "kombi-video"}

func (s *Settings) view() *SettingsView {
	v := &SettingsView{Conf: string(s.Data["hud-vector.conf"]), Notes: []string{}, At: time.Now().Format("15:04:05")}
	menu, conf := confLines(string(s.Data["hud-menu.conf"])), confLines(v.Conf)
	for _, o := range options {
		o.Value, o.From = o.Default, "domyślne"
		switch o.Kind {
		case flagK:
			o.From = "auto"
			if _, on := s.Data[o.Key]; on {
				o.Value = "on"
			} else if s.App[o.Key] {
				o.Value, o.From = "on", "ręcznie"
			} else {
				o.Value = "off"
			}
		case "map":
			if b, ok := s.Hand[o.Key]; ok {
				o.Value, o.From = strings.TrimSpace(string(b)), "auto"
				if o.Value == "1" {
					o.Value = "auto"
				}
				if o.Value == "off" || o.Value == "" {
					o.Value = "0"
				}
				if !o.valid(o.Value) { // another car's profile: shown as it is
					o.Choices = append(append([][2]string{}, o.Choices...), [2]string{o.Value, o.Value})
				}
			}
		default:
			if x, ok := menu[o.Key]; ok {
				o.Value, o.From = x, "menu"
			} else if x, ok := conf[o.Key]; ok {
				o.Value, o.From = x, "plik"
			}
		}
		v.Options = append(v.Options, o)
	}
	if regexp.MustCompile(`(?m)^\s*(profile|cycle)\s*=`).MatchString(v.Conf) {
		v.Notes = append(v.Notes, "W hud-vector.conf jest włączony profil. Jego wartości wygrywają z tymi tutaj.")
	}
	env := string(s.Data["nbt-aad.env"])
	for name, key := range envOver {
		if regexp.MustCompile(`(?m)^\s*(export\s+)?` + name + `=`).MatchString(env) {
			v.Notes = append(v.Notes, fmt.Sprintf("„%s” jest ustawione w nbt-aad.env i to ustawienie wygrywa.", option(key).Label))
		}
	}
	sort.Strings(v.Notes)
	return v
}

// loadSettings reads them for the window.
func (a *App) loadSettings(j *Job) error {
	j.step("Czytam ustawienia z auta")
	var s *Settings
	if err := a.linked(j, func() error {
		i, err := a.car.Info()
		if err != nil {
			return err
		}
		a.setInfo(i)
		if i.Car == "x4" {
			return msgf("To jest X4. Ustawienia zmieniam tylko w G31.")
		}
		s, err = a.readSettings()
		return err
	}); err != nil {
		return err
	}
	a.setView(s.view())
	j.setResult("Ustawienia odczytane.")
	return nil
}

// putFile writes a small file under another name, reads it back and renames it.
func (a *App) putFile(path string, data []byte) error {
	next := path + ".nbtnew"
	if err := a.car.write(next, data, noCount); err != nil {
		return err
	}
	var back bytes.Buffer
	if err := a.car.read(next, &back, noCount); err != nil {
		return err
	}
	if !bytes.Equal(back.Bytes(), data) {
		a.car.sh("rm -f " + quote(next))
		return msgf("Ustawienie nie dotarło w całości do auta. Niczego nie zmieniłem.")
	}
	_, err := a.car.sh(fmt.Sprintf("chmod 644 %s && mv -f %s %s || exit 1", quote(next), quote(next), quote(path)))
	return err
}

// changeSettings writes only what differs, after a copy, and reads it all again.
func (a *App) changeSettings(j *Job, set map[string]string, conf *string) error {
	for k, v := range set {
		if o := option(k); o == nil || !o.valid(v) {
			return msgf("Zła wartość „%s” dla %s.", v, k)
		}
	}
	if conf != nil {
		c := strings.ReplaceAll(*conf, "\r\n", "\n")
		if c != "" && !strings.HasSuffix(c, "\n") {
			c += "\n"
		}
		if len(c) > 8000 {
			return msgf("hud-vector.conf jest za długi: auto czyta najwyżej 8000 znaków.")
		}
		conf = &c
	}
	j.step("Sprawdzam auto")
	if err := a.linked(j, func() error { _, err := a.car.requireG31(false); return err }); err != nil {
		return err
	}
	j.step("Kopiuję obecne ustawienia na laptop")
	s, err := a.saveSettings(j)
	if err != nil {
		return err
	}
	j.step("Zapisuję zmiany w aucie")
	p := a.car.P
	menu, restart := map[string]string{}, false
	var on, off []string
	for k, v := range set {
		o := option(k)
		restart = restart || o.Start
		switch {
		case o.Kind == flagK && v == "on":
			on = append(on, k)
		case o.Kind == flagK:
			off = append(off, k)
			if s.App[k] {
				j.note("„%s” jest włączone plikiem obok programu, więc zostanie włączone.", o.Label)
			}
		case o.Kind != "map":
			menu[k] = v
		}
	}
	err = a.linked(j, func() error {
		if v, ok := set["kombi-video"]; ok {
			if err := a.putFile(p.Hand+"/kombi-video", []byte(v+"\n")); err != nil {
				return err
			}
		}
		if conf != nil {
			if err := a.putFile(p.Data+"/hud-vector.conf", []byte(*conf)); err != nil {
				return err
			}
		}
		if len(menu) > 0 {
			t, err := menuPut(string(s.Data["hud-menu.conf"]), menu)
			if err != nil {
				return err
			}
			if err := a.putFile(p.Data+"/hud-menu.conf", []byte(t)); err != nil {
				return err
			}
		}
		var sh strings.Builder
		for _, k := range on {
			f := quote(p.Data + "/" + k)
			fmt.Fprintf(&sh, "[ -f %s ] || ( : > %s ) || exit 1\n", f, f)
		}
		for _, k := range off {
			fmt.Fprintf(&sh, "rm -f %s || exit 1\n", quote(p.Data+"/"+k))
		}
		_, err := a.car.sh(sh.String())
		return err
	})
	if err != nil {
		return err
	}
	j.step("Czytam ustawienia jeszcze raz i porównuję")
	var now *Settings
	if err := a.linked(j, func() (err error) { now, err = a.readSettings(); return }); err != nil {
		return err
	}
	v := now.view()
	a.setView(v)
	var wrong []string
	for _, o := range v.Options {
		want, ours := set[o.Key]
		if ours && want != "" && o.Value != want && o.From != "ręcznie" {
			wrong = append(wrong, o.Label)
		}
	}
	if conf != nil && v.Conf != *conf {
		wrong = append(wrong, "hud-vector.conf")
	}
	if len(wrong) > 0 {
		return msgf("Nie wszystko się zapisało: %s.", strings.Join(wrong, ", "))
	}
	if restart {
		j.setResult("Zapisane i sprawdzone.", "Część zmian zadziała po ponownym uruchomieniu Android Auto (Restart w jego menu).")
	} else {
		j.setResult("Zapisane i sprawdzone. Zmiany działają od razu.")
	}
	return nil
}

// restoreSettings puts a copy back: its files as they were, and our switches that it does not have go off.
func (a *App) restoreSettings(j *Job, name string) error {
	dir := filepath.Join(a.Data, "ustawienia", filepath.Base(name))
	load := func(sub string) (map[string][]byte, error) {
		m := map[string][]byte{}
		es, err := os.ReadDir(filepath.Join(dir, sub))
		for _, e := range es {
			b, err := os.ReadFile(filepath.Join(dir, sub, e.Name()))
			if err != nil {
				return nil, err
			}
			m[e.Name()] = b
		}
		return m, err
	}
	data, err := load("dane")
	if err != nil || len(data) == 0 {
		return msgf("Ta kopia ustawień jest pusta albo jej nie ma.")
	}
	hand, err := load("var-opt-aa")
	if err != nil {
		return err
	}
	j.step("Sprawdzam auto")
	if err := a.linked(j, func() error { _, err := a.car.requireG31(true); return err }); err != nil {
		return err
	}
	j.step("Kopiuję obecne ustawienia na laptop")
	s, err := a.saveSettings(j)
	if err != nil {
		return err
	}
	j.step("Przywracam ustawienia z kopii")
	p := a.car.P
	err = a.linked(j, func() error {
		for n, b := range data {
			if old, ok := s.Data[n]; !ok || !bytes.Equal(old, b) {
				if err := a.putFile(p.Data+"/"+n, b); err != nil {
					return err
				}
			}
		}
		if b, ok := hand["kombi-video"]; ok && !bytes.Equal(s.Hand["kombi-video"], b) {
			if err := a.putFile(p.Hand+"/kombi-video", b); err != nil {
				return err
			}
		}
		var sh strings.Builder
		drop := []string{"hud-menu.conf", "hud-vector.conf"}
		for _, o := range options {
			if o.Kind == flagK {
				drop = append(drop, o.Key)
			}
		}
		for _, n := range drop {
			if _, keep := data[n]; !keep {
				fmt.Fprintf(&sh, "rm -f %s\n", quote(p.Data+"/"+n))
			}
		}
		_, err := a.car.sh(sh.String())
		return err
	})
	if err != nil {
		return err
	}
	j.step("Czytam ustawienia jeszcze raz i porównuję")
	var now *Settings
	if err := a.linked(j, func() (err error) { now, err = a.readSettings(); return }); err != nil {
		return err
	}
	for n, b := range data {
		if !bytes.Equal(now.Data[n], b) {
			return msgf("%s nie zgadza się z kopią.", n)
		}
	}
	a.setView(now.view())
	j.setResult("Ustawienia z kopii " + filepath.Base(name) + " są z powrotem w aucie.")
	return nil
}

func (a *App) settingsCopies() []string {
	out := []string{}
	es, _ := os.ReadDir(filepath.Join(a.Data, "ustawienia"))
	for i := len(es) - 1; i >= 0; i-- {
		if es[i].IsDir() {
			out = append(out, es[i].Name())
		}
	}
	return out
}

func toJSON(v any) []byte { b, _ := json.Marshal(v); return b }
