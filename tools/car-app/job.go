// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0

package main

import (
	"errors"
	"fmt"
	"log"
	"sync"
	"time"
)

type Step struct {
	Text  string `json:"text"`
	State string `json:"state"` // run, ok, warn, fail
}

// Job is the one thing the program is doing. The window reads it twice a second.
type Job struct {
	mu       sync.Mutex
	Title    string     `json:"title"`
	Steps    []Step     `json:"steps"`
	Done     int64      `json:"done"`
	Total    int64      `json:"total"`
	Rate     float64    `json:"rate"` // bytes a second
	Left     int        `json:"left"` // seconds
	What     string     `json:"what"`
	Question string     `json:"question"`
	Yes      string     `json:"yes"`
	State    string     `json:"state"` // run, ok, warn, fail
	Result   string     `json:"result"`
	Next     []string   `json:"next"`
	Rows     [][]string `json:"rows"`
	Folder   string     `json:"folder"`
	Busy     bool       `json:"busy"` // must not be interrupted
	cancel   bool
	answer   chan bool
	from     time.Time
	fromDone int64
}

var errCancel = errors.New("cancelled")

func newJob(title string) *Job {
	return &Job{Title: title, State: "run", Steps: []Step{}, Next: []string{}, Rows: [][]string{}, answer: make(chan bool, 1)}
}

func (j *Job) step(f string, a ...any) {
	j.mu.Lock()
	defer j.mu.Unlock()
	j.endStep("ok")
	j.Steps = append(j.Steps, Step{fmt.Sprintf(f, a...), "run"})
	j.Total, j.Done, j.What, j.Rate, j.Left = 0, 0, "", 0, 0
	log.Printf("%s: %s", j.Title, j.Steps[len(j.Steps)-1].Text)
}

func (j *Job) endStep(state string) {
	if n := len(j.Steps); n > 0 && j.Steps[n-1].State == "run" {
		j.Steps[n-1].State = state
	}
}

func (j *Job) note(f string, a ...any) {
	j.mu.Lock()
	defer j.mu.Unlock()
	run := len(j.Steps) > 0 && j.Steps[len(j.Steps)-1].State == "run"
	s := Step{fmt.Sprintf(f, a...), "warn"}
	log.Printf("%s: ! %s", j.Title, s.Text)
	if run { // the running step stays the last one
		j.Steps = append(j.Steps[:len(j.Steps)-1], s, j.Steps[len(j.Steps)-1])
		return
	}
	j.Steps = append(j.Steps, s)
}

func (j *Job) total(n int64) {
	j.mu.Lock()
	j.Total, j.Done, j.from, j.fromDone = n, 0, time.Now(), 0
	j.mu.Unlock()
}

func (j *Job) add(n int) {
	j.mu.Lock()
	defer j.mu.Unlock()
	j.Done += int64(n)
	if s := time.Since(j.from).Seconds(); s > 0.5 {
		j.Rate = float64(j.Done-j.fromDone) / s
		if j.Rate > 0 && j.Total >= j.Done {
			j.Left = int(float64(j.Total-j.Done) / j.Rate)
		}
	}
}

// skipTo sets the progress without counting it as speed.
func (j *Job) skipTo(n int64) {
	j.mu.Lock()
	j.Done, j.from, j.fromDone = n, time.Now(), n
	j.mu.Unlock()
}

func (j *Job) setResult(s string, next ...string) {
	j.mu.Lock()
	j.Result = s
	j.Next = append(j.Next, next...)
	j.mu.Unlock()
}

func (j *Job) what(s string) { j.mu.Lock(); j.What = s; j.mu.Unlock() }
func (j *Job) busy(b bool)   { j.mu.Lock(); j.Busy = b; j.mu.Unlock() }

func (j *Job) cancelled() bool { j.mu.Lock(); defer j.mu.Unlock(); return j.cancel }

// ask waits for Damian. No answer in ten minutes is a no.
func (j *Job) ask(question, yes string) bool {
	j.mu.Lock()
	j.Question, j.Yes = question, yes
	j.mu.Unlock()
	defer func() { j.mu.Lock(); j.Question = ""; j.mu.Unlock() }()
	select {
	case a := <-j.answer:
		log.Printf("%s: %s -> %v", j.Title, question, a)
		return a
	case <-time.After(10 * time.Minute):
		return false
	}
}

func (j *Job) finish(err error) {
	j.mu.Lock()
	defer j.mu.Unlock()
	j.Busy = false
	if err == nil {
		j.endStep("ok")
		if j.State == "run" {
			j.State = "ok"
		}
		log.Printf("%s: done: %s", j.Title, j.Result)
		return
	}
	j.endStep("fail")
	j.State = "fail"
	var m Msg
	switch {
	case errors.Is(err, errCancel):
		j.State, j.Result = "warn", "Przerwane."
	case errors.As(err, &m):
		j.Result = string(m)
	case errors.Is(err, errLink):
		j.Result = "Połączenie z autem się zerwało. Włącz w NBTApps SSH i „Let other apps connect”, a potem spróbuj jeszcze raz."
	default:
		j.Result = "Coś poszło nie tak: " + err.Error()
	}
	log.Printf("%s: failed: %v", j.Title, err)
}

// linked runs f, and runs it again when the link broke, after waiting for it to come back. NBTApps drops it often.
// f must be safe to repeat.
func (a *App) linked(j *Job, f func() error) error {
	for try := 0; ; try++ {
		if j.cancelled() {
			return errCancel
		}
		err := a.car.Connect()
		if err == nil {
			err = f()
			if !errors.Is(err, errLink) {
				return err
			}
		} else if try == 0 {
			return err // never was a link: say why at once
		}
		if try >= 40 {
			return errLink
		}
		if try == 0 {
			j.note("Połączenie się zerwało. Czekam, aż wróci: sprawdź w NBTApps „Let other apps connect”.")
		}
		for n := 0; n < int(a.retryWait/(100*time.Millisecond))+1 && !j.cancelled(); n++ {
			time.Sleep(100 * time.Millisecond)
		}
	}
}
