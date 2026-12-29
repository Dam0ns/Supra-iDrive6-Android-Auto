// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0

//go:build !windows

package main

import (
	"errors"
	"os"
	"os/exec"
	"syscall"
)

func hideWindow(*exec.Cmd) {}

const canRemember = false

func dieWithUs(*exec.Cmd) {}

func stayAwake() {}

func lockFile(path string) (func(), bool) {
	f, err := os.OpenFile(path, os.O_CREATE|os.O_RDWR, 0o600)
	if err != nil {
		return func() {}, true
	}
	if syscall.Flock(int(f.Fd()), syscall.LOCK_EX|syscall.LOCK_NB) != nil {
		f.Close()
		return nil, false
	}
	return func() { f.Close() }, true
}

func protect([]byte) ([]byte, error)   { return nil, errors.New("only on Windows") }
func unprotect([]byte) ([]byte, error) { return nil, errors.New("only on Windows") }
