// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0

//go:build !windows

package main

import "os/exec"

func hideWindow(*exec.Cmd) {}
