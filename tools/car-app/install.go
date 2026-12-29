// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0

package main

import (
	"bytes"
	"debug/elf"
	"encoding/json"
	"errors"
	"fmt"
	"log"
	"os"
	"path/filepath"
	"sort"
	"strings"
	"time"
)

func stamp() string { return time.Now().Format("20060102-150405") }

// newDir makes a folder named after the time, never one that is there already.
func newDir(parent string) (string, error) {
	if err := os.MkdirAll(parent, 0o755); err != nil {
		return "", err
	}
	for n := 1; ; n++ {
		d := filepath.Join(parent, stamp())
		if n > 1 {
			d += fmt.Sprintf("-%d", n)
		}
		if err := os.Mkdir(d, 0o755); !os.IsExist(err) || n > 99 {
			return d, err
		}
	}
}

// carFiles lists which of our files the car has, with their sizes.
func (a *App) carFiles() (map[string]Entry, error) {
	p := a.car.P
	var s strings.Builder
	for _, d := range fileDefs {
		q := quote(d.carPath(p))
		fmt.Fprintf(&s, "[ -f %s ] && ls -l %s\n", q, q)
	}
	out, err := a.car.sh(s.String())
	if err != nil {
		return nil, err
	}
	m := map[string]Entry{}
	for _, e := range parseLsAll(out) {
		for _, d := range fileDefs {
			if e.Path == d.carPath(p) {
				m[d.Name] = e
			}
		}
	}
	return m, nil
}

// fetchProgram reads our files from the car.
func (a *App) fetchProgram(j *Job) (map[string][]byte, error) {
	var have map[string]Entry
	if err := a.linked(j, func() (err error) { have, err = a.carFiles(); return }); err != nil {
		return nil, err
	}
	var total, base int64
	for _, e := range have {
		total += e.Size
	}
	j.total(total)
	out := map[string][]byte{}
	for _, d := range fileDefs {
		e, ok := have[d.Name]
		if !ok {
			continue
		}
		j.what(d.Name)
		var b bytes.Buffer
		err := a.linked(j, func() error {
			b.Reset()
			j.skipTo(base)
			return a.car.read(e.Path, &b, j.add)
		})
		if err != nil {
			return nil, err
		}
		if int64(b.Len()) != e.Size {
			return nil, msgf("%s: odczytałem %d z %d B. Spróbuj jeszcze raz.", d.Name, b.Len(), e.Size)
		}
		base += e.Size
		out[d.Name] = b.Bytes()
	}
	return out, nil
}

// known names the package on this PC that these files are.
func (a *App) known(hashes map[string]string) string {
	var hit []string
	for _, p := range a.packages() {
		same := len(p.Hashes) > 0
		for n, h := range p.Hashes {
			same = same && hashes[n] == h
		}
		if same {
			hit = append(hit, p.Name)
		}
	}
	return strings.Join(hit, " = ")
}

func hashAll(files map[string][]byte) map[string]string {
	m := map[string]string{}
	for n, b := range files {
		m[n] = hashOf(b)
	}
	return m
}

// saveProgram keeps the car's present files on this PC, as a package that can be put back.
func (a *App) saveProgram(files map[string][]byte) (string, string, error) {
	hashes := hashAll(files)
	was := a.known(hashes)
	dir, err := newDir(filepath.Join(a.Data, "kopie"))
	if err != nil {
		return "", was, err
	}
	m := manifest{Made: time.Now().Format("2006-01-02 15:04"), Was: was, Hashes: hashes, Absent: []string{}}
	for _, d := range fileDefs {
		b, ok := files[d.Name]
		if !ok {
			m.Absent = append(m.Absent, d.Name)
			continue
		}
		p := filepath.Join(dir, d.Name)
		if err := os.WriteFile(p, b, 0o644); err != nil {
			return "", was, err
		}
		if back, err := os.ReadFile(p); err != nil || hashOf(back) != hashes[d.Name] {
			return "", was, msgf("Kopia %s na laptopie nie wyszła. Niczego nie zmieniłem w aucie.", d.Name)
		}
	}
	b, _ := json.MarshalIndent(m, "", " ")
	return dir, was, os.WriteFile(filepath.Join(dir, manifestName), b, 0o644)
}

var libDirs = []string{"/proc/boot", "/lib", "/usr/lib", "/lib/dll", "/opt/lib", "/usr/local/lib", "/opt/hmi/ID5/lib", "/opt/car/lib"}

// checkLibraries: a program that needs a library or a function the car lacks would not start at all.
func (a *App) checkLibraries(j *Job, old, now map[string][]byte) error {
	oldLibs, oldSyms := imports(old)
	libs, syms := imports(now)
	missing := map[string]bool{}
	for _, l := range newNames(oldLibs, libs) {
		missing["biblioteka "+l] = true
	}
	fresh := newNames(oldSyms, syms)
	want := map[string]bool{}
	for _, s := range fresh {
		want[s] = true
	}
	if len(want) > 0 { // look for them in the libraries themselves
		var script strings.Builder
		var names []string
		for l := range libs {
			names = append(names, l)
		}
		sort.Strings(names)
		for _, l := range names {
			for _, d := range libDirs {
				q := quote(a.libRoot + d + "/" + l)
				fmt.Fprintf(&script, "[ -f %s ] && echo %s\n", q, q)
			}
		}
		var out string
		if err := a.linked(j, func() (err error) { out, err = a.car.sh(script.String()); return }); err != nil {
			return err
		}
		done := map[string]bool{}
		for _, path := range strings.Fields(out) {
			base := path[strings.LastIndex(path, "/")+1:]
			if len(want) == 0 || done[base] {
				continue
			}
			j.what("biblioteka " + base)
			var b bytes.Buffer
			if err := a.linked(j, func() error { b.Reset(); return a.car.read(path, &b, noCount) }); err != nil {
				return err
			}
			if f, err := elf.NewFile(bytes.NewReader(b.Bytes())); err == nil {
				done[base] = true
				ds, err := f.DynamicSymbols()
				if err != nil || len(ds) == 0 { // without its section table, as in a boot image: the names are still in it
					for s := range want {
						if bytes.Contains(b.Bytes(), []byte("\x00"+s+"\x00")) {
							delete(want, s)
						}
					}
				}
				for _, s := range ds {
					if s.Section != elf.SHN_UNDEF {
						delete(want, s.Name)
					}
				}
			}
		}
	}
	for s := range want {
		missing["funkcja "+s+" ("+syms[s]+")"] = true
	}
	if len(missing) == 0 {
		return nil
	}
	var l []string
	for m := range missing {
		l = append(l, m)
	}
	sort.Strings(l)
	log.Printf("not found in the car: %s", strings.Join(l, ", "))
	if len(l) > 6 {
		l = append(l[:6], fmt.Sprintf("i %d innych", len(l)-6))
	}
	if j.ask("Ta paczka potrzebuje rzeczy, których nie używa obecna wersja i których nie znalazłem w radiu: "+strings.Join(l, ", ")+
		". Program może się przez to nie uruchomić. Radzę przerwać i zapytać Claude.", "Wgraj mimo to") {
		return nil
	}
	return errCancel
}

func (a *App) checkGear(j *Job, i CarInfo) error {
	switch i.Gear {
	case "P":
		return nil
	case "other":
		return msgf("Skrzynia nie jest na P. Wgrywam tylko na postoju.")
	}
	if j.ask("Nie mogę odczytać biegu z auta. Czy auto stoi na P?", "Tak, stoi na P") {
		return nil
	}
	return errCancel
}

// In these scripts ( : > file ) has its brackets for a reason: a failed redirection of the special ":" ends the whole
// shell, and on a partition mounted read-only that is just what the probe is for.

// switchScript puts the checked new files in place by renaming. It finishes even when the link breaks, and puts
// everything back when a step fails.
func switchScript(p Paths, put, gone []FileDef, unlock bool) string {
	var s strings.Builder
	w := func(f string, a ...any) { fmt.Fprintf(&s, f+"\n", a...) }
	keep := p.Data + "/nbt-wgraj-old"
	w("trap '' 1 13")
	w("D=%s; P=%s; A=%s; K=%s; O=%s; RO=0", quote(p.Data), quote(p.Plugin), quote(p.App), quote(keep), quote(p.PluginOld))
	w("lock() { [ $RO = 1 ] && { mount -ur %s || echo WARN ro; }; }", quote(p.SysDisk))
	// Only for a file that has been moved: its old one comes back, or there was none and the new one goes.
	w("back() { if [ -f \"$1\" ]; then mv -f \"$1\" \"$2\"; else rm -f \"$2\"; fi; }")
	w("undo() {")
	for _, d := range append(append([]FileDef{}, put...), gone...) {
		if d.Plugin {
			w("  [ -f $K/did.%[1]s ] && back \"$O/%[1]s\" \"$P/%[1]s\"", d.Name)
			w("  rm -f \"$P/%s.nbtnew\"", d.Name)
		} else {
			w("  [ -f $K/did.%[1]s ] && back \"$K/%[1]s\" \"$A/%[1]s\"", d.Name)
		}
	}
	w("  rmdir \"$O\" 2>/dev/null; rm -f \"$D/nbt-wgraj.stan\"; }") // rmdir: never a file that could not go back
	w("fail() { echo \"FAIL $1\"; undo; lock; exit 0; }")
	w("P1=$(pidin ar) || { echo FAIL pidin; exit 0; }")
	w("case \"$P1\" in *nbt-aad\\ *|*nbt-aad|*\"nbt-aad\n\"*|*kombi-player*) echo FAIL running; exit 0 ;; esac")
	w("rm -rf \"$K\"; mkdir -p \"$K\" || fail keep")
	w("echo switching > \"$D/nbt-wgraj.stan\" || fail mark")
	if unlock {
		w("if ( : > \"$P/.nbt-wgraj\" ) 2>/dev/null; then rm -f \"$P/.nbt-wgraj\"; else mount -uw %s || fail unlock; RO=1; fi", quote(p.SysDisk))
		w("rm -rf \"$O\"; mkdir -p \"$O\" \"$P\" || fail old")
		// First all copies onto the same disk, then only renames.
		for _, d := range put {
			if d.Plugin {
				w("cp \"$D/nbt-wgraj-new/%[1]s\" \"$P/%[1]s.nbtnew\" && chmod 644 \"$P/%[1]s.nbtnew\" || fail copy-%[1]s", d.Name)
			}
		}
	}
	move := func(d FileDef, dst, old, src string) {
		w("if [ -f \"%s\" ]; then mv -f \"%s\" \"%s\" || fail away-%s; fi", dst, dst, old, d.Name)
		w("( : > \"$K/did.%s\" ) || { [ -f \"%s\" ] && mv -f \"%s\" \"%s\"; fail did; }", d.Name, old, old, dst)
		if src != "" {
			w("mv -f \"%s\" \"%s\" || fail put-%s", src, dst, d.Name)
		}
	}
	for _, d := range put {
		if d.Plugin {
			move(d, "$P/"+d.Name, "$O/"+d.Name, "$P/"+d.Name+".nbtnew")
		} else {
			move(d, "$A/"+d.Name, "$K/"+d.Name, "$A/"+d.Name+".nbtnew")
		}
	}
	for _, d := range gone {
		if d.Plugin {
			move(d, "$P/"+d.Name, "$O/"+d.Name, "")
		} else {
			move(d, "$A/"+d.Name, "$K/"+d.Name, "")
		}
	}
	w("echo written > \"$D/nbt-wgraj.stan\"")
	w("lock")
	w("echo SWITCHED")
	return s.String()
}

// undoScript puts back what the last switchScript took away.
func undoScript(p Paths, put, gone []FileDef, unlock bool) string {
	s := switchScript(p, put, gone, unlock)
	s = s[:strings.Index(s, "P1=$(pidin")]
	if unlock {
		s += fmt.Sprintf("if ( : > \"$P/.nbt-wgraj\" ) 2>/dev/null; then rm -f \"$P/.nbt-wgraj\"; else mount -uw %s || { echo FAIL unlock; exit 0; }; RO=1; fi\n", quote(p.SysDisk))
	}
	return s + "undo; lock; echo UNDONE\n"
}

// installProgram puts a package, or a copy made earlier, into the G31.
func (a *App) installProgram(j *Job, dir string) error {
	c, p := a.car, a.car.P
	j.step("Sprawdzam paczkę na laptopie")
	pkg := loadPackage(dir)
	if len(pkg.Errors) > 0 {
		return Msg("Paczka ma błędy, niczego nie wgrałem. " + strings.Join(pkg.Errors, " "))
	}
	for _, w := range pkg.Warnings {
		j.note("%s", w)
	}

	j.step("Sprawdzam auto: czy to G31, czy stoi i czy Android Auto jest zatrzymane")
	var info CarInfo
	if err := a.linked(j, func() (err error) { info, err = c.requireG31(true); return }); err != nil {
		return err
	}
	if err := a.checkGear(j, info); err != nil {
		return err
	}

	j.step("Kopiuję ustawienia z auta na laptop")
	if _, err := a.saveSettings(j); err != nil {
		return err
	}
	j.step("Kopiuję obecną wersję z auta na laptop")
	old, err := a.fetchProgram(j)
	if err != nil {
		return err
	}
	oldHash := hashAll(old)
	backup, was, err := a.saveProgram(old)
	if err != nil {
		return err
	}
	if was == "" {
		was = "wersja, której nie ma na laptopie"
	}
	j.note("W aucie jest teraz: %s. Kopia: %s", was, filepath.Base(backup))

	var put, gone []FileDef
	var bytesUp int64
	unlock := false
	for _, d := range fileDefs {
		if b, ok := pkg.data[d.Name]; ok && oldHash[d.Name] != pkg.Hashes[d.Name] {
			put = append(put, d)
			bytesUp += int64(len(b))
			unlock = unlock || d.Plugin
		}
	}
	for _, n := range pkg.Absent {
		if _, there := old[n]; there {
			if d, ok := fileDef(n); ok {
				gone = append(gone, d)
				unlock = unlock || d.Plugin
			}
		}
	}
	if len(put)+len(gone) == 0 {
		j.setResult("Ta wersja już jest w aucie, wszystkie pliki się zgadzają.")
		if info.Unfinished { // an install that was cut off after the change
			return a.linked(j, func() error { _, err := c.sh(finishScript(p, true)); return err })
		}
		return nil
	}

	j.step("Sprawdzam, czy radio ma wszystko, czego paczka potrzebuje")
	if err := a.checkLibraries(j, old, pkg.data); err != nil {
		return err
	}
	if info.FreeKB >= 0 && info.FreeKB < bytesUp/1024*2+2048 {
		return msgf("W radiu jest za mało miejsca: %d MB wolnego.", info.FreeKB/1024)
	}
	if unlock {
		var free int64 = -1
		if err := a.linked(j, func() error {
			out, err := c.sh("df -k " + quote(p.Opt) + " 2>/dev/null")
			for _, l := range strings.Split(out, "\n") {
				if n := parseDf(l); n >= 0 {
					free = n
				}
			}
			return err
		}); err != nil {
			return err
		}
		if free >= 0 && free < bytesUp/1024+1024 {
			return msgf("Na partycji z menu iDrive jest za mało miejsca: %d MB wolnego.", free/1024)
		}
	}

	j.step("Wysyłam %d plików do radia, jeszcze nic nie podmieniam", len(put))
	staged := func(d FileDef) string {
		if d.Plugin {
			return p.Data + "/nbt-wgraj-new/" + d.Name
		}
		return p.App + "/" + d.Name + ".nbtnew"
	}
	clean := func() { // best effort
		var s strings.Builder
		fmt.Fprintf(&s, "rm -rf %s\n", quote(p.Data+"/nbt-wgraj-new"))
		for _, d := range fileDefs {
			if !d.Plugin {
				fmt.Fprintf(&s, "rm -f %s\n", quote(staged(d)))
			}
		}
		if c.connected() {
			c.sh(s.String())
		}
	}
	j.total(bytesUp * 2)
	var base int64
	for _, d := range put {
		data := pkg.data[d.Name]
		err := a.linked(j, func() error {
			j.what(d.Name)
			j.skipTo(base)
			if _, err := c.sh("mkdir -p " + quote(p.Data+"/nbt-wgraj-new")); err != nil {
				return err
			}
			if err := c.write(staged(d), data, j.add); err != nil {
				return err
			}
			j.what(d.Name + ", sprawdzam")
			var back bytes.Buffer
			if err := c.read(staged(d), &back, j.add); err != nil {
				return err
			}
			if hashOf(back.Bytes()) != pkg.Hashes[d.Name] {
				return msgf("%s nie dotarł w całości do radia. Niczego nie podmieniłem, spróbuj jeszcze raz.", d.Name)
			}
			_, err := c.sh("chmod 755 " + quote(staged(d)))
			return err
		})
		if err != nil {
			clean()
			return err
		}
		base += int64(len(data)) * 2
	}

	j.step("Ostatnie sprawdzenie auta przed podmianą")
	if err := a.linked(j, func() (err error) { info, err = c.requireG31(true); return }); err != nil {
		clean()
		return err
	}
	if info.Gear == "other" {
		clean()
		return msgf("Skrzynia nie jest już na P. Niczego nie podmieniłem.")
	}
	if j.cancelled() {
		clean()
		return errCancel
	}
	// What an install that could not tidy up left behind: undo must never put that back.
	if err := a.linked(j, func() error {
		_, err := c.sh(fmt.Sprintf("rm -rf %s/did.*\nfor f in %[1]s/did.*; do [ -f \"$f\" ] && exit 1; done\n:", quote(p.Data+"/nbt-wgraj-old")))
		return err
	}); err != nil {
		clean()
		return err
	}
	j.busy(true)
	j.step("Podmieniam pliki, nie wyłączaj radia")
	out, err := c.sh(switchScript(p, put, gone, unlock))
	switch {
	case errors.Is(err, errLink):
		// The script goes on without us: give it time, then look at what is there.
		j.note("Połączenie zerwało się w trakcie podmiany. Radio kończy ją samo, zaraz sprawdzę wynik.")
		time.Sleep(a.settle)
		for end := time.Now().Add(9 * a.settle); time.Now().Before(end); time.Sleep(a.settle / 10) {
			state := ""
			if a.linked(j, func() (err error) {
				state, err = c.sh("[ -f " + quote(p.Data+"/nbt-wgraj.stan") + " ] && cat " + quote(p.Data+"/nbt-wgraj.stan"))
				return
			}) != nil || !strings.Contains(state, "switching") {
				break
			}
		}
	case strings.Contains(out, "FAIL"):
		clean()
		if strings.Contains(out, "FAIL running") {
			return msgf("Android Auto właśnie się uruchomiło, więc niczego nie podmieniłem. Naciśnij Force Stop i spróbuj jeszcze raz.")
		}
		log.Printf("switch: %s", out)
		return msgf("Podmiana się nie udała i radio wróciło do poprzedniej wersji. Naciśnij „Sprawdź”, żeby to potwierdzić. Szczegóły są w dzienniku.")
	case err != nil || !strings.Contains(out, "SWITCHED"):
		log.Printf("switch: %v: %s", err, out)
		return msgf("Nie wiem, czy podmiana się udała. Nie uruchamiaj Android Auto i naciśnij „Sprawdź”.")
	}
	if strings.Contains(out, "WARN ro") {
		j.note("Partycja z menu iDrive została odblokowana do zapisu. Wróci do normy po restarcie radia.")
	}

	j.step("Czytam pliki z radia i porównuję z paczką")
	want := map[string]string{}
	for n, h := range oldHash {
		want[n] = h
	}
	for n, h := range pkg.Hashes {
		want[n] = h
	}
	for _, d := range gone {
		delete(want, d.Name)
	}
	now, err := a.fetchProgram(j)
	if err != nil {
		if errors.Is(err, errLink) || errors.Is(err, errCancel) {
			return msgf("Pliki zostały podmienione, ale nie zdążyłem ich sprawdzić. Nie uruchamiaj Android Auto. Połącz się i naciśnij „Sprawdź”.")
		}
		return err
	}
	if len(differences(oldHash, hashAll(now))) == 0 {
		clean()
		return msgf("Podmiana nie doszła do skutku, w aucie jest cała poprzednia wersja. Spróbuj jeszcze raz.")
	}
	if diff := differences(want, hashAll(now)); len(diff) > 0 {
		j.step("Pliki się nie zgadzają, wracam do poprzedniej wersji")
		err := a.linked(j, func() error {
			out, err := c.sh(undoScript(p, put, gone, unlock))
			if err == nil && !strings.Contains(out, "UNDONE") {
				err = fmt.Errorf("undo: %s", out)
			}
			return err
		})
		if err == nil { // look, do not believe
			if now, err = a.fetchProgram(j); err == nil && len(differences(oldHash, hashAll(now))) > 0 {
				err = fmt.Errorf("undo: %v", differences(oldHash, hashAll(now)))
			}
		}
		if err != nil {
			log.Print(err)
			return msgf("Nie zgadza się: %s. Nie udało się też wrócić do poprzedniej wersji. Nie uruchamiaj Android Auto i wgraj kopię %s z zakładki Cofnij.", strings.Join(diff, ", "), filepath.Base(backup))
		}
		clean()
		return msgf("Nie zgadzało się: %s. W aucie jest z powrotem poprzednia wersja.", strings.Join(diff, ", "))
	}
	j.step("Sprzątam po wgrywaniu")
	if err := a.linked(j, func() error {
		_, err := c.sh(finishScript(p, unlock))
		return err
	}); err != nil {
		j.note("Nie usunąłem plików tymczasowych. To nie przeszkadza, zrobi to następne wgrywanie.")
	}
	clean()
	j.mu.Lock()
	j.Result = fmt.Sprintf("Wgrane i sprawdzone: %s. Wszystkie pliki w radiu zgadzają się z paczką.", pkg.Name)
	j.Next = []string{"W NBTApps wybierz menu > Restart iDrive. Nie włączaj wcześniej Android Auto.",
		"Uruchom Android Auto i zobacz, czy HUD wygląda normalnie.",
		"Włącz znowu SSH w NBTApps i naciśnij tu „Sprawdź”, a zobaczę, czy nowa wersja działa.",
		"Gdyby coś było nie tak: zakładka Cofnij, kopia " + filepath.Base(backup) + "."}
	j.mu.Unlock()
	return nil
}

// finishScript keeps one full set of the replaced files in the data dir and leaves nothing on BMW's partition.
func finishScript(p Paths, unlock bool) string {
	s := fmt.Sprintf("K=%s; O=%s\nrm -f \"$K\"/did.*\n", quote(p.Data+"/nbt-wgraj-old"), quote(p.PluginOld))
	if unlock {
		s += fmt.Sprintf(`RO=0
if ( : > %[1]s/.nbt-wgraj ) 2>/dev/null; then rm -f %[1]s/.nbt-wgraj; else mount -uw %[2]s && RO=1; fi
for f in "$O"/*; do [ -f "$f" ] && cp "$f" "$K/"; done
rm -rf "$O"
[ $RO = 1 ] && mount -ur %[2]s
`, quote(p.Plugin), quote(p.SysDisk))
	}
	return s + "rm -f " + quote(p.Data+"/nbt-wgraj.stan")
}

// differences names the files that are not as wanted.
func differences(want, have map[string]string) []string {
	var out []string
	for n, h := range want {
		if have[n] == "" {
			out = append(out, n+" (brak)")
		} else if have[n] != h {
			out = append(out, n)
		}
	}
	for n := range have {
		if want[n] == "" {
			out = append(out, n+" (nadmiarowy)")
		}
	}
	sort.Strings(out)
	return out
}

// verify only reads: every file against a package, and whether the programs run.
func (a *App) verify(j *Job, dir string) error {
	j.step("Sprawdzam auto")
	var info CarInfo
	if err := a.linked(j, func() (err error) { info, err = a.car.Info(); return }); err != nil {
		return err
	}
	a.setInfo(info)
	if info.Car == "x4" {
		return msgf("To jest X4. Ten program sprawdza tylko paczki dla G31.")
	}
	j.step("Czytam pliki z radia")
	files, err := a.fetchProgram(j)
	if err != nil {
		return err
	}
	have := hashAll(files)
	name := a.known(have)
	var pkg *Package
	if dir != "" {
		pkg = loadPackage(dir)
	}
	same := pkg != nil && len(pkg.Hashes) > 0
	rows := [][]string{}
	for _, d := range fileDefs {
		h, there := have[d.Name]
		state := "jest"
		if pkg != nil {
			want, inPkg := pkg.Hashes[d.Name]
			switch {
			case !inPkg && !there:
				continue
			case !inPkg:
				state = "nie ma go w paczce"
			case !there:
				state, same = "brak w aucie", false
			case want == h:
				state = "zgadza się"
			default:
				state, same = "inny niż w paczce", false
			}
		} else if !there {
			state = "brak w aucie"
		}
		rows = append(rows, []string{d.Name, state, short(h)})
	}
	j.step("Sprawdzam, czy programy działają")
	out := ""
	if err := a.linked(j, func() (err error) {
		p := a.car.P
		out, err = a.car.sh(fmt.Sprintf(`for f in %[1]s/nbt-aad %[1]s/kombi-player; do [ -x "$f" ] || echo "noexec=$f"; done
[ -f %[2]s/nbt-wgraj.stan ] && echo "stan=$(cat %[2]s/nbt-wgraj.stan)"
[ -f %[2]s/usblog ] && echo usblog=1
[ -f %[2]s/no-log ] && echo nolog=1
pidin ar | while read -r l; do echo "proc=$l"; done`, p.App, p.Data))
		return
	}); err != nil {
		return err
	}
	daemon, player := false, false
	for _, l := range strings.Split(out, "\n") {
		k, v, _ := strings.Cut(l, "=")
		if k == "proc" && runningRe.MatchString(v) {
			daemon = daemon || strings.Contains(v, "nbt-aad") && !strings.Contains(v, "kombi-player")
			player = player || strings.Contains(v, "kombi-player")
		}
		if k == "noexec" {
			j.note("Program nie ma prawa uruchomienia: %s", v)
			same = false
		}
	}
	rings, there, err := a.carRings(j)
	if err != nil {
		return err
	}
	switch {
	case rings != nil:
		s := ", bez dróg dojazdu"
		if rings.Ways {
			s = ", z drogami dojazdu"
		}
		rows = append(rows, []string{"Baza rond", fmt.Sprintf("mapa z %s, rond: %d", rings.day(), rings.N) + s, short(rings.Hash)})
	case there:
		rows = append(rows, []string{"Baza rond", "inny format albo uszkodzona, wgraj ją jeszcze raz", ""})
	default:
		rows = append(rows, []string{"Baza rond", "nie ma, HUD pokazuje zwykłe ikony", ""})
	}
	usb := "wyłączone"
	if strings.Contains(out, "usblog=1") {
		if usb = "włączone"; len(info.Sticks) == 0 {
			usb = "włączone, ale nie widzę pendrive’a"
		}
	}
	if strings.Contains(out, "nolog=1") {
		usb = "wyłączone opcją „Wyłącz wszystkie logi”"
	}
	yes := map[bool]string{true: "działa", false: "nie działa"}
	rows = append(rows, []string{"Android Auto (nbt-aad)", yes[daemon], ""}, []string{"Obraz na HUD (kombi-player)", yes[player], ""},
		[]string{"Logi na pendrive", usb, ""})
	j.mu.Lock()
	defer j.mu.Unlock()
	j.Rows = rows
	if name == "" {
		name = "wersja, której nie ma na laptopie"
	}
	switch {
	case pkg == nil:
		j.Result = "W aucie jest: " + name + "."
	case same:
		j.Result = fmt.Sprintf("Zgadza się. W aucie jest %s, wszystkie %d plików takich samych jak w paczce.", pkg.Name, len(pkg.Hashes))
	default:
		j.State = "warn"
		j.Result = fmt.Sprintf("W aucie nie ma %s. Jest: %s.", pkg.Name, name)
	}
	if strings.Contains(out, "stan=switching") {
		j.State = "warn"
		j.Next = append(j.Next, "Ostatnia podmiana plików nie dobiegła końca. Wgraj paczkę jeszcze raz albo cofnij ją.")
	}
	return nil
}

func short(h string) string {
	if len(h) > 12 {
		return h[:12]
	}
	return h
}
