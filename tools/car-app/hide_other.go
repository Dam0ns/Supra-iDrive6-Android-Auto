// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0

//go:build !windows

package main

import (
	"errors"
	"os/exec"
)

func hideWindow(*exec.Cmd) {}

const canRemember = false

func dieWithUs(*exec.Cmd) {}

func protect([]byte) ([]byte, error)   { return nil, errors.New("only on Windows") }
func unprotect([]byte) ([]byte, error) { return nil, errors.New("only on Windows") }
