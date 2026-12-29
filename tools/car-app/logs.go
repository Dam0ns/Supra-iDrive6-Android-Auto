// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0

package main

import (
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"os"
	"path/filepath"
	"strings"
)

type LogFile struct {
	Kind string `json:"kind"` // log, frames, moments
	Src  string `json:"src"`
	Rel  string `json:"rel"` // where it goes in the folder on this PC
	Size int64  `json:"size"`
	Id   string `json:"id"` // tells a file from a later one of the same name
	Have bool   `json:"have"`
}

type LogList struct {
	From  string    `json:"from"` // "auto" or a folder on this PC
	Files []LogFile `json:"files"`
	Stick bool      `json:"stick"`
	At    string    `json:"at"`
}

func kindOf(rel string) string {
	switch {
	case strings.HasPrefix(rel, "aa-frames/"):
		return "frames"
	case strings.HasPrefix(rel, "aa-moments/"):
		return "moments"
	case strings.HasPrefix(rel, "nbt-aad") && (strings.HasSuffix(rel, ".log") || strings.HasSuffix(rel, ".out")):
		return "log"
	}
	return ""
}

// safeRel: names come from a USB stick, and end up as paths on this PC.
func safeRel(rel string) bool {
	return filepath.IsLocal(filepath.FromSlash(rel)) && !strings.ContainsAny(rel, "\\:*?\"<>|\x00")
}

func (a *App) carLogs() (*LogList, error) {
	p := a.car.P
	out, err := a.car.sh(fmt.Sprintf(`for d in %[1]s/umass*; do
  [ -d "$d" ] || continue
  echo "STICK $d"
  for f in "$d"/nbt-aad*.log "$d"/aa-frames/* "$d"/aa-moments/*/*; do [ -f "$f" ] && ls -l "$f"; done
done
for f in %[2]s/nbt-aad*.log %[2]s/nbt-aad-pf_aa.out; do [ -f "$f" ] && ls -l "$f"; done`, p.Mnt, p.Shm))
	if err != nil {
		return nil, err
	}
	l := &LogList{From: "auto", Files: []LogFile{}}
	stick, sticks := "", 0
	for _, line := range strings.Split(out, "\n") {
		if s, ok := strings.CutPrefix(line, "STICK "); ok {
			stick, l.Stick = s, true
			sticks++
			continue
		}
		e, ok := parseLs(line)
		if !ok {
			continue
		}
		rel, sub := "", ""
		if r, ok := strings.CutPrefix(e.Path, stick+"/"); ok && stick != "" {
			rel = r
			if sticks > 1 {
				sub = fmt.Sprintf("pendrive-%d/", sticks)
			}
		} else if r, ok := strings.CutPrefix(e.Path, p.Shm+"/"); ok {
			rel, sub = r, "ram/"
		}
		k := kindOf(rel)
		if k == "" || !safeRel(sub+rel) {
			continue
		}
		l.Files = append(l.Files, LogFile{Kind: k, Src: e.Path, Rel: sub + rel, Size: e.Size, Id: fmt.Sprintf("%s|%d|%s", rel, e.Size, e.Stamp)})
	}
	return l, nil
}

// folderLogs: the stick itself in this PC, or any folder with its files. Much quicker than Bluetooth.
func folderLogs(dir string) *LogList {
	l := &LogList{From: dir, Files: []LogFile{}, Stick: true}
	for _, pat := range []string{"nbt-aad*.log", "aa-frames/*", "aa-moments/*/*"} {
		m, _ := filepath.Glob(filepath.Join(dir, filepath.FromSlash(pat)))
		for _, f := range m {
			st, err := os.Stat(f)
			if err != nil || !st.Mode().IsRegular() {
				continue
			}
			rel, _ := filepath.Rel(dir, f)
			rel = filepath.ToSlash(rel)
			if k := kindOf(rel); k != "" {
				l.Files = append(l.Files, LogFile{Kind: k, Src: f, Rel: rel, Size: st.Size(), Id: fmt.Sprintf("%s|%d|%d", rel, st.Size(), st.ModTime().Unix())})
			}
		}
	}
	return l
}

// sticks: the drives of this PC that hold our files.
func sticks() []string {
	out := []string{}
	if filepath.Separator != '\\' {
		return out
	}
	for c := 'D'; c <= 'Z'; c++ {
		if d := string(c) + `:\`; len(folderLogs(d).Files) > 0 {
			out = append(out, d)
		}
	}
	return out
}

func (a *App) havePath() string { return filepath.Join(a.Data, "zgrane.json") }

func (a *App) have() map[string]bool {
	m := map[string]bool{}
	if b, err := os.ReadFile(a.havePath()); err == nil {
		json.Unmarshal(b, &m)
	}
	return m
}

func (a *App) listLogs(j *Job, from string) error {
	j.step("Szukam logów i obrazów")
	var l *LogList
	if from == "auto" {
		if err := a.linked(j, func() (err error) {
			i, err := a.car.Info()
			if err != nil {
				return err
			}
			a.setInfo(i)
			if i.Car == "x4" {
				return msgf("To jest X4, a ten program zgrywa logi z G31.")
			}
			l, err = a.carLogs()
			return
		}); err != nil {
			return err
		}
	} else {
		l = folderLogs(from)
	}
	have := a.have()
	for i := range l.Files {
		l.Files[i].Have = l.Files[i].Kind != "log" && have[l.Files[i].Id]
	}
	a.setLogs(l)
	if len(l.Files) == 0 {
		j.setResult("Nie znalazłem żadnych logów ani obrazów.")
	} else {
		j.setResult(fmt.Sprintf("Znalezione pliki: %d.", len(l.Files)))
	}
	if from == "auto" && !l.Stick {
		j.note("W radiu nie widzę pendrive'a, więc są tylko logi z pamięci.")
	}
	return nil
}

const block = 65536

// pullLogs copies what was listed: kinds, only pictures not copied before, logs whole or their last tailMB.
func (a *App) pullLogs(j *Job, kinds map[string]bool, all bool, tailMB int, empty bool) error {
	l := a.logs()
	if l == nil {
		return msgf("Najpierw sprawdź, co jest do zgrania.")
	}
	type part struct {
		f    LogFile
		from int64
	}
	var ps []part
	var total int64
	for _, f := range l.Files {
		if !kinds[f.Kind] || (f.Have && !all) {
			continue
		}
		p := part{f: f}
		if tail := int64(tailMB) << 20; f.Kind == "log" && tailMB > 0 && f.Size > tail {
			p.from = (f.Size - tail) / block * block
		}
		total += f.Size - p.from
		ps = append(ps, p)
	}
	if len(ps) == 0 {
		j.setResult("Nie ma nic nowego do zgrania.")
		return nil
	}
	dir, err := newDir(filepath.Join(a.Root, "logi"))
	if err != nil {
		return err
	}
	j.mu.Lock()
	j.Folder = dir
	j.mu.Unlock()
	j.step("Zgrywam %d plików", len(ps))
	j.total(total)
	have := a.have()
	keep := func() { os.WriteFile(a.havePath(), toJSON(have), 0o644) }
	defer keep()
	var base int64
	copied := 0
	var gone []string
	for _, p := range ps {
		if j.cancelled() {
			j.setResult(fmt.Sprintf("Zgrane %d z %d plików.", copied, len(ps)))
			return errCancel
		}
		j.what(p.f.Rel)
		dst := filepath.Join(dir, filepath.FromSlash(p.f.Rel))
		if p.from > 0 {
			dst = strings.TrimSuffix(dst, ".log") + "-koniec.log"
		}
		if err := os.MkdirAll(filepath.Dir(dst), 0o755); err != nil {
			return err
		}
		var err error
		if l.From == "auto" {
			err = a.pullOne(j, p.f, p.from, dst, base)
		} else {
			err = copyLocal(p.f, p.from, dst, j.add)
		}
		if err != nil {
			os.Remove(dst)
			if errors.Is(err, errGone) {
				gone = append(gone, p.f.Rel)
				base += p.f.Size - p.from
				j.skipTo(base)
				continue
			}
			return err
		}
		base += p.f.Size - p.from
		j.skipTo2(base)
		copied++
		have[p.f.Id] = true
		if copied%20 == 0 {
			keep()
		}
	}
	if len(gone) > 0 {
		j.note("%d plików zniknęło albo zmieniło się w trakcie: %s", len(gone), gone[0])
	}
	if empty {
		var done []LogFile
		for _, p := range ps {
			if p.f.Kind == "log" && p.from == 0 && !strings.HasPrefix(p.f.Rel, "ram/") {
				done = append(done, p.f)
			}
		}
		if err := a.emptyLogs(j, l.From, dir, done); err != nil {
			return err
		}
	}
	j.setResult(fmt.Sprintf("Zgrane %d plików, %.1f MB.", copied, float64(base)/(1<<20)))
	return nil
}

var errGone = errors.New("gone or changed")

// skipTo2 corrects the count after a file without forgetting the speed.
func (j *Job) skipTo2(n int64) { j.mu.Lock(); j.Done = n; j.mu.Unlock() }

type limited struct {
	w       io.Writer
	n, skip int64
}

// Write takes what fits: a log goes on growing while it is copied.
func (l *limited) Write(b []byte) (int, error) {
	if l.skip > 0 {
		k := min(l.skip, int64(len(b)))
		l.skip -= k
		if k < int64(len(b)) {
			if n, err := l.Write(b[k:]); err != nil {
				return n, err
			}
		}
		return len(b), nil
	}
	if int64(len(b)) > l.n {
		if _, err := l.w.Write(b[:l.n]); err != nil {
			return 0, err
		}
		l.n = 0
		return len(b), nil
	}
	n, err := l.w.Write(b)
	l.n -= int64(n)
	return n, err
}

// pullOne copies one file and goes on where it stopped after a broken link.
func (a *App) pullOne(j *Job, f LogFile, from int64, dst string, base int64) error {
	w, err := os.Create(dst)
	if err != nil {
		return err
	}
	defer w.Close()
	want := f.Size - from
	err = a.linked(j, func() error {
		st, err := w.Stat()
		if err != nil {
			return err
		}
		at := st.Size() / block * block
		if err := w.Truncate(at); err != nil {
			return err
		}
		if _, err := w.Seek(at, io.SeekStart); err != nil {
			return err
		}
		j.skipTo(base + at)
		a.mu.Lock()
		dd := a.info.dd
		a.mu.Unlock()
		cmd, skip := "cat "+quote(f.Src), from+at // without dd the first part comes again and is thrown away
		count := (want - at + block - 1) / block
		if dd && (from+at > 0 || f.Size > 4*block) {
			skip = 0
			cmd = fmt.Sprintf("dd if=%s bs=%d skip=%d count=%d 2>/dev/null", quote(f.Src), block, (from+at)/block, count)
		}
		err = a.car.exec(cmd, nil, countWriter{&limited{w, want - at, skip}, func(n int) {
			j.add(n)
			if j.cancelled() {
				a.car.Close() // stops the copy
			}
		}})
		if err != nil && !errors.Is(err, errLink) {
			return errGone
		}
		return err
	})
	if err != nil {
		return err
	}
	if st, err := w.Stat(); err != nil || st.Size() != want {
		return errGone
	}
	return w.Close()
}

func copyLocal(f LogFile, from int64, dst string, add func(int)) error {
	r, err := os.Open(f.Src)
	if err != nil {
		return errGone
	}
	defer r.Close()
	if _, err := r.Seek(from, io.SeekStart); err != nil {
		return err
	}
	w, err := os.Create(dst)
	if err != nil {
		return err
	}
	defer w.Close()
	n, err := io.Copy(countWriter{w, add}, io.LimitReader(r, f.Size-from))
	if err != nil {
		return err
	}
	if n != f.Size-from {
		return errGone
	}
	return w.Close()
}

// emptyLogs clears the logs on the stick, each only while it is as long as the whole copy here.
func (a *App) emptyLogs(j *Job, from, dir string, files []LogFile) error {
	if len(files) == 0 {
		return nil
	}
	j.step("Opróżniam zgrane logi na pendrivie")
	for _, f := range files {
		if st, err := os.Stat(filepath.Join(dir, filepath.FromSlash(f.Rel))); err != nil || st.Size() != f.Size {
			return msgf("Kopia %s nie jest cała, więc niczego nie opróżniłem.", f.Rel)
		}
	}
	if from != "auto" {
		for _, f := range files {
			if st, err := os.Stat(f.Src); err != nil || st.Size() != f.Size {
				j.note("%s zmienił się, zostawiam go.", f.Rel)
			} else if err := os.Truncate(f.Src, 0); err != nil {
				return msgf("Nie mogę opróżnić %s.", f.Rel)
			}
		}
		return nil
	}
	return a.linked(j, func() error {
		if i, err := a.car.requireG31(false); err != nil {
			return err
		} else if i.Running {
			j.note("Android Auto działa i dopisuje do logów, więc ich nie opróżniam.")
			return nil
		}
		var s strings.Builder
		for _, f := range files {
			q := quote(f.Src)
			fmt.Fprintf(&s, "set -- $(ls -l %s); if [ \"$5\" = %d ]; then ( : > %s ) || echo READONLY; else echo CHANGED; fi\n", q, f.Size, q)
		}
		out, err := a.car.sh(s.String())
		if strings.Contains(out, "CHANGED") {
			j.note("Część logów zdążyła urosnąć, zostawiam je.")
		}
		if strings.Contains(out, "READONLY") {
			j.note("Nie mogę opróżnić logów, bo pendrive jest zablokowany do zapisu.")
		}
		return err
	})
}
