// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0

package main

// A package is a folder binaries-*: the two programs, the five files of the iDrive app and, in newer ones, the reader.

import (
	"bytes"
	"crypto/sha256"
	"debug/elf"
	"encoding/hex"
	"encoding/json"
	"fmt"
	"os"
	"path/filepath"
	"regexp"
	"sort"
	"strings"
	"time"
)

type FileDef struct {
	Name     string
	Plugin   bool
	Optional bool
	Elf      bool
}

// In the order they are put in place: the daemon last.
var fileDefs = []FileDef{
	{"NbtAad.manifest", true, false, false},
	{"NbtAad.xml", true, false, false},
	{"NbtAad_ALL_Texts.zip", true, false, false},
	{"NbtAad_ALL_Images.zip", true, false, false},
	{"libNbtAad.so", true, false, true},
	{"car-data-reader", false, true, true},
	{"kombi-player", false, false, true},
	{"nbt-aad", false, false, true},
}

func fileDef(name string) (FileDef, bool) {
	for _, d := range fileDefs {
		if d.Name == name {
			return d, true
		}
	}
	return FileDef{}, false
}

func (d FileDef) carPath(p Paths) string {
	if d.Plugin {
		return p.Plugin + "/" + d.Name
	}
	return p.App + "/" + d.Name
}

type Package struct {
	Name     string            `json:"name"`
	Dir      string            `json:"dir"`
	Time     string            `json:"time"`
	Errors   []string          `json:"errors"`
	Warnings []string          `json:"warnings"`
	Hashes   map[string]string `json:"hashes"`
	Checked  int               `json:"checked"` // how many files the package's own list of checksums covers
	Bytes    int64             `json:"bytes"`
	Backup   bool              `json:"backup"`
	Absent   []string          `json:"absent"` // a copy of the car's state: files the car did not have
	Rings    *Rings            `json:"rings"`
	data     map[string][]byte
}

func hashOf(b []byte) string { h := sha256.Sum256(b); return hex.EncodeToString(h[:]) }

var sumRe = regexp.MustCompile(`(?i)\b[0-9a-f]{64}\b`)

const manifestName = "kopia.json"

type manifest struct {
	Made   string            `json:"made"`
	Was    string            `json:"was"`
	Hashes map[string]string `json:"hashes"`
	Absent []string          `json:"absent"`
}

// Packages that were built and must not go into a car. A file of this name in a package's folder does the same, its first
// line says why.
const stopName = "NIE-WGRYWAC.txt"

var revoked = map[string]string{
	"pkg11":        "może zasłonić ostrzeżenie BMW",
	"debug6-ronda": "ma błąd w rysowaniu rond, zastępuje ją debug8",
	"debug7-ronda": "ma błąd w rysowaniu rond, zastępuje ją debug8",
}

// findFile: the plugin files may lie in a Releases folder, as in a release.
func findFile(dir, name string) string {
	for _, p := range []string{filepath.Join(dir, name), filepath.Join(dir, "Releases", name)} {
		if st, err := os.Stat(p); err == nil && st.Mode().IsRegular() {
			return p
		}
	}
	return ""
}

// loadPackage reads a package and checks all that can be checked without the car.
func loadPackage(dir string) *Package {
	p := &Package{Name: filepath.Base(dir), Dir: dir, Hashes: map[string]string{}, data: map[string][]byte{}, Errors: []string{}, Warnings: []string{}}
	bad := func(f string, a ...any) { p.Errors = append(p.Errors, fmt.Sprintf(f, a...)) }
	warn := func(f string, a ...any) { p.Warnings = append(p.Warnings, fmt.Sprintf(f, a...)) }
	if st, err := os.Stat(dir); err != nil || !st.IsDir() {
		bad("Nie ma takiego folderu.")
		return p
	}
	for part, why := range revoked {
		if strings.Contains(p.Name, part) {
			bad("Tej paczki nie wolno wgrywać: %s.", why)
		}
	}
	if b, err := os.ReadFile(filepath.Join(dir, stopName)); err == nil {
		why, _, _ := strings.Cut(strings.TrimSpace(strings.ToValidUTF8(string(b[:min(len(b), 300)]), "")), "\n")
		bad("Tej paczki nie wolno wgrywać: %s", why)
	}
	absent := map[string]bool{}
	if b, err := os.ReadFile(filepath.Join(dir, manifestName)); err == nil {
		var m manifest
		if json.Unmarshal(b, &m) != nil {
			bad("Opis kopii jest uszkodzony.")
		}
		p.Backup, p.Absent = true, m.Absent
		for _, n := range m.Absent {
			absent[n] = true
		}
	}
	var newest time.Time
	for _, d := range fileDefs {
		path := findFile(dir, d.Name)
		if path == "" {
			if !d.Optional && !absent[d.Name] {
				bad("Brakuje pliku %s.", d.Name)
			}
			continue
		}
		st, _ := os.Stat(path)
		if st.Size() == 0 || st.Size() > 40<<20 {
			bad("Plik %s ma dziwny rozmiar (%d B).", d.Name, st.Size())
			continue
		}
		b, err := os.ReadFile(path)
		if err != nil {
			bad("Nie mogę odczytać %s.", d.Name)
			continue
		}
		if st.ModTime().After(newest) {
			newest = st.ModTime()
		}
		p.data[d.Name], p.Hashes[d.Name] = b, hashOf(b)
		p.Bytes += int64(len(b))
		if d.Elf {
			if f, err := elf.NewFile(bytes.NewReader(b)); err != nil || f.Machine != elf.EM_ARM || f.Class != elf.ELFCLASS32 {
				bad("%s nie jest programem na radio (ARM).", d.Name)
			}
		}
		if (d.Name == "nbt-aad" || d.Name == "libNbtAad.so") && !bytes.Contains(b, []byte(pkgID)) {
			bad("%s jest za stary: nie zna folderów NBTApps.", d.Name)
		}
		if strings.HasSuffix(d.Name, ".zip") && !bytes.HasPrefix(b, []byte("PK")) {
			bad("%s nie jest archiwum zip.", d.Name)
		}
	}
	if !newest.IsZero() {
		p.Time = newest.Format("2006-01-02 15:04")
	}
	var err error
	if p.Rings, err = loadRings(dir); err != nil {
		bad("%v", err)
	}
	p.checkSums(dir, bad, warn)
	return p
}

// checkSums holds the files against every checksum the package's text files name.
func (p *Package) checkSums(dir string, bad, warn func(string, ...any)) {
	es, _ := os.ReadDir(dir)
	seen, wrong := map[string]bool{}, map[string]string{}
	all := map[string]string{}
	for n, h := range p.Hashes {
		all[n] = h
	}
	if p.Rings != nil {
		all[ringsName] = p.Rings.Hash
		if p.Rings.Ways {
			all[waysName] = hashOf(p.Rings.ways)
		}
	}
	for _, e := range es {
		n := strings.ToLower(e.Name())
		i, err := e.Info()
		if err != nil || !i.Mode().IsRegular() {
			continue
		}
		text := strings.HasSuffix(n, ".txt") || strings.HasSuffix(n, ".md") || strings.HasSuffix(n, ".json") || strings.Contains(n, "sha256")
		if !text {
			if _, known := fileDef(e.Name()); !known && e.Name() != ringsName && e.Name() != waysName {
				warn("Plik %s nie należy do paczki, pominę go.", e.Name())
			}
			continue
		}
		if i.Size() > 1<<20 {
			continue
		}
		b, _ := os.ReadFile(filepath.Join(dir, e.Name()))
		b = bytes.TrimPrefix(b, []byte("\xef\xbb\xbf"))
		for _, l := range strings.Split(string(b), "\n") {
			sum := sumRe.FindAllString(l, -1)
			if len(sum) != 1 {
				continue
			}
			for name, have := range all {
				if !regexp.MustCompile(`(^|[^\w.-])` + regexp.QuoteMeta(name) + `($|[^\w.-])`).MatchString(l) {
					continue
				}
				if strings.EqualFold(sum[0], have) {
					seen[name] = true
				} else {
					wrong[name] = e.Name()
				}
			}
		}
	}
	for name, in := range wrong { // unless the text names an older build's file beside the right one
		if !seen[name] {
			bad("Suma kontrolna %s nie zgadza się z %s: plik jest uszkodzony albo z innej wersji.", name, in)
		}
	}
	delete(seen, ringsName)
	delete(seen, waysName)
	p.Checked = len(seen)
	if p.Checked < len(p.Hashes) && len(p.Hashes) > 0 {
		warn("Paczka ma sumy kontrolne dla %d z %d plików.", p.Checked, len(p.Hashes))
	}
}

// listPackages: every folder beside this program that holds an nbt-aad, the newest first.
func listPackages(root string) []*Package {
	out := []*Package{}
	es, _ := os.ReadDir(root)
	for _, e := range es {
		d := filepath.Join(root, e.Name())
		if e.IsDir() && strings.HasPrefix(e.Name(), "binaries-") && findFile(d, "nbt-aad") != "" {
			out = append(out, loadPackage(d))
		}
	}
	sort.SliceStable(out, func(a, b int) bool { return out[a].Time > out[b].Time })
	return out
}

// imports: the libraries and the outside names the programs need, and what they bring themselves.
func imports(files map[string][]byte) (libs, syms map[string]string) {
	libs, syms = map[string]string{}, map[string]string{}
	for _, d := range fileDefs {
		b, ok := files[d.Name]
		if !ok || !d.Elf {
			continue
		}
		f, err := elf.NewFile(bytes.NewReader(b))
		if err != nil {
			continue
		}
		l, _ := f.ImportedLibraries()
		for _, x := range l {
			libs[x] = d.Name
		}
		s, _ := f.DynamicSymbols()
		for _, x := range s {
			if x.Section == elf.SHN_UNDEF && x.Name != "" && elf.ST_BIND(x.Info) != elf.STB_WEAK {
				syms[x.Name] = d.Name
			}
		}
	}
	return
}

func newNames(old, now map[string]string) []string {
	var out []string
	for n := range now {
		if _, ok := old[n]; !ok {
			out = append(out, n)
		}
	}
	sort.Strings(out)
	return out
}
