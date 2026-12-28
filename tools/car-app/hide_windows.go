// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
package main

import (
	"os/exec"
	"syscall"
)

// No console window flashes up for adb.exe or powershell.exe.
func hideWindow(c *exec.Cmd) {
	c.SysProcAttr = &syscall.SysProcAttr{HideWindow: true, CreationFlags: 0x08000000}
}
