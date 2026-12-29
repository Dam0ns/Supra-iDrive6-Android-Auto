// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0

package main

// A copy of the logs that can be given to somebody else. The logs name streets, music, phones and Wi-Fi networks, and the
// MOST lines carry the car's position as bytes. What is not known to be harmless goes: a quoted text, any letters outside
// ASCII (our own messages have none) and every row of bytes. The originals stay as they are.

import (
	"archive/zip"
	"bufio"
	"bytes"
	"errors"
	"fmt"
	"io"
	"io/fs"
	"os"
	"path/filepath"
	"regexp"
	"strings"
)

var (
	mostRe     = regexp.MustCompile(`^(.*\[MOSTLOG\].* len=\d+:).*`)
	quoteOpen  = regexp.MustCompile(`(^|[\s=(\[:,;/>])(['"„])`)
	jsonKeyRe  = regexp.MustCompile(`"(\w+)"\s*:`)
	jsonRe     = regexp.MustCompile(`^[\s{}\[\],:\d.eE+-]*$`)
	jsonWordRe = regexp.MustCompile(`\b(true|false|null)\b`)
	ownKeyRe   = regexp.MustCompile(`(?i)lat|lon|pos|coord|vin|num|name|street|addr|dest|serial|phone|call`)
	safeTagRe  = regexp.MustCompile(`\[(VideoManager|ANI|Browser|kombi-player|VideoRate|SDR)\]`)
	bytesRe    = regexp.MustCompile(`(?i)\b[0-9a-f]{2}(?:[ :-][0-9a-f]{2}){5,}\b`)
	longHexRe  = regexp.MustCompile(`(?i)\b[0-9a-f]{24,}\b`)
	macRe      = regexp.MustCompile(`(?i)\b[0-9a-fx]{2}(?::[0-9a-fx]{2}){5}\b`)
	vinRe      = regexp.MustCompile(`\b[A-HJ-NPR-Z0-9]{17}\b`)
	mailRe     = regexp.MustCompile(`[\w.+-]+@[\w-]+\.[\w.-]+`)
	telRe      = regexp.MustCompile(`\+\d[\d ()-]{7,}\d`)
	decimalsRe = regexp.MustCompile(`-?\b\d{1,3}\.\d{4,}\b`)
	motionRe   = regexp.MustCompile(`\b(speed|heading|height|bearing|altitude|raw)([= ])-?\d[\d.]*`)
	carSpeedRe = regexp.MustCompile(`\(-?[\d.]+ m/s\)`)
	secretRe   = regexp.MustCompile(`(?i)\b(lat|latitude|lat_e7|lon|longitude|lon_e7|lng|vin|ssid|bssid|psk|pass\w*|password|key_mgmt|token|serial\w*|imei|station|title|artist|album|road|street|plate|model)(\s*[=:]\s*|\s+is\s+)([^\s,;()]+)`)
	tagRe      = regexp.MustCompile(`^((?:\s*\[[^\]]*\])*\s*[\x20-\x7e]{0,24}?[:\s])`)
	userDirRe  = regexp.MustCompile(`(?i)([a-z]:\\users\\|/home/)[^\\/\s]+`)
)

const gone = "***"

// harmlessJSON: numbers and switches of the car, without a key that could be a place, a number or a name.
func harmlessJSON(s string) bool {
	if !strings.HasPrefix(s, "{") {
		return false
	}
	for _, k := range jsonKeyRe.FindAllStringSubmatch(s, -1) {
		if ownKeyRe.MatchString(k[1]) {
			return false
		}
	}
	return jsonRe.MatchString(jsonWordRe.ReplaceAllString(jsonKeyRe.ReplaceAllString(s, ""), ""))
}

// hideQuoted takes out everything from the first opening quote to the last closing one: a street may have an apostrophe.
func hideQuoted(l string) string {
	m := quoteOpen.FindStringSubmatchIndex(l)
	if m == nil {
		return l
	}
	open, body := l[m[4]:m[5]], m[5]
	end := strings.LastIndexAny(l[body:], `'"”`)
	if end < 0 {
		return l[:body] + gone
	}
	if in := l[body : body+end]; open == "'" && harmlessJSON(in) {
		return l
	}
	return l[:body] + gone + l[body+end:]
}

func cleanLine(l string) string {
	if m := mostRe.FindStringSubmatch(l); m != nil {
		return m[1] + " " + gone
	}
	if i := strings.Index(l, "[Media] "); i >= 0 { // title - artist [playing, app, album ..., 1s/2s]
		tail := ""
		for _, w := range []string{" [playing,", " [paused,", " [stopped,"} {
			if strings.Contains(l, w) {
				tail = w[:len(w)-1] + "]"
			}
		}
		return l[:i] + "[Media] " + gone + tail
	}
	if !safeTagRe.MatchString(l) {
		l = hideQuoted(l)
	}
	l = secretRe.ReplaceAllStringFunc(l, func(s string) string {
		m := secretRe.FindStringSubmatch(s)
		if strings.HasPrefix(m[3], "'"+gone) || strings.HasPrefix(m[3], "\""+gone) {
			return s
		}
		return m[1] + m[2] + gone
	})
	if strings.Contains(l, "[GPS]") || strings.Contains(l, ">>> Sensor") { // speed and heading by the second draw the way driven
		l = motionRe.ReplaceAllString(carSpeedRe.ReplaceAllString(l, "("+gone+" m/s)"), "$1$2"+gone)
	}
	for _, r := range []*regexp.Regexp{macRe, bytesRe, longHexRe, mailRe, telRe, decimalsRe} {
		l = r.ReplaceAllString(l, gone)
	}
	l = vinRe.ReplaceAllStringFunc(l, func(s string) string {
		if strings.ContainsAny(s, "ABCDEFGHJKLMNPRSTUVWXYZ") && strings.ContainsAny(s, "0123456789") {
			return gone
		}
		return s
	})
	l = userDirRe.ReplaceAllString(l, "${1}"+gone)
	for _, r := range l {
		if r > 126 { // not one of our own messages: only its beginning stays
			return tagRe.FindString(strings.ToValidUTF8(asciiHead(l), "")) + gone
		}
	}
	return l
}

func asciiHead(l string) string {
	for i := 0; i < len(l); i++ {
		if l[i] > 126 {
			return l[:i]
		}
	}
	return l
}

// cleanLog copies a log line by line; a line too long for a log line is dropped.
func cleanLog(w io.Writer, r io.Reader, add func(int)) (hidden int, err error) {
	in, out := bufio.NewReaderSize(countReader{r, add}, 1<<16), bufio.NewWriter(w)
	for {
		b, long, err := in.ReadLine()
		if err == io.EOF {
			return hidden, out.Flush()
		}
		if err != nil {
			return hidden, err
		}
		l := gone
		if !long {
			l = cleanLine(string(bytes.ReplaceAll(b, []byte{0}, nil)))
		}
		for long && err == nil {
			_, long, err = in.ReadLine()
		}
		if l != string(b) {
			hidden++
		}
		if _, err := out.WriteString(l + "\n"); err != nil {
			return hidden, err
		}
	}
}

// pulled lists the folders of fetched logs that hold a log, the newest first.
func (a *App) pulled() []string {
	out := []string{}
	es, _ := os.ReadDir(filepath.Join(a.Root, "logi"))
	for i := len(es) - 1; i >= 0; i-- {
		if es[i].IsDir() && len(logsIn(filepath.Join(a.Root, "logi", es[i].Name()))) > 0 {
			out = append(out, es[i].Name())
		}
	}
	return out
}

func logsIn(dir string) []string {
	var out []string
	filepath.WalkDir(dir, func(p string, d fs.DirEntry, err error) error {
		if err == nil && d.Type().IsRegular() && strings.HasPrefix(d.Name(), "nbt-aad") && (strings.HasSuffix(p, ".log") || strings.HasSuffix(p, ".out")) {
			out = append(out, p)
		}
		return nil
	})
	return out
}

// share makes one zip of a folder's logs without private data. Pictures and settings never go in.
func (a *App) share(j *Job, name string) error {
	top := filepath.Join(a.Root, "logi")
	dir := filepath.Join(top, filepath.Base(name))
	files := logsIn(dir)
	if name == "" || len(files) == 0 {
		return msgf("W tym folderze nie ma logów.")
	}
	j.step("Usuwam prywatne dane z logów")
	var total int64
	for _, f := range files {
		if st, err := os.Stat(f); err == nil {
			total += st.Size()
		}
	}
	j.total(total)
	dst := filepath.Join(top, filepath.Base(name)+"-do-wyslania.zip")
	tmp := dst + ".part"
	defer os.Remove(tmp)
	hidden, err := func() (int, error) {
		w, err := os.Create(tmp)
		if err != nil {
			return 0, err
		}
		defer w.Close()
		z, n := zip.NewWriter(w), 0
		for _, f := range files {
			rel, _ := filepath.Rel(dir, f)
			j.what(rel)
			o, err := z.Create(filepath.ToSlash(rel))
			if err != nil {
				return n, err
			}
			r, err := os.Open(f)
			if err != nil {
				return n, err
			}
			k, err := cleanLog(o, r, func(b int) { j.add(b) })
			r.Close()
			if n += k; err != nil {
				return n, err
			}
			if j.cancelled() {
				return n, errCancel
			}
		}
		return n, errors.Join(z.Close(), w.Close())
	}()
	if err != nil {
		return err
	}
	if err := os.Rename(tmp, dst); err != nil {
		return err
	}
	j.mu.Lock()
	j.Folder = top
	j.mu.Unlock()
	j.setResult(fmt.Sprintf("Gotowe: %s. Coś zasłoniłem w %d wierszach.", filepath.Base(dst), hidden),
		"Nie ma w nim ulic, muzyki, nazw telefonów i sieci, pozycji, kierunku jazdy ani obrazów. Godziny jazdy zostały.",
		"Zanim wyślesz go komuś obcemu, rzuć okiem na plik: program zasłania to, co umie rozpoznać.")
	return nil
}
