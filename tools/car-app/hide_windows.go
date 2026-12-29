// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0

package main

import (
	"log"
	"os"
	"os/exec"
	"sync"
	"syscall"
	"unsafe"

	"golang.org/x/sys/windows"
)

const canRemember = true

// No console window flashes up for adb.exe or powershell.exe.
func hideWindow(c *exec.Cmd) {
	c.SysProcAttr = &syscall.SysProcAttr{HideWindow: true, CreationFlags: 0x08000000}
}

var ourJob = sync.OnceValues(func() (windows.Handle, error) {
	h, err := windows.CreateJobObject(nil, nil)
	if err != nil {
		return 0, err
	}
	var i windows.JOBOBJECT_EXTENDED_LIMIT_INFORMATION
	i.BasicLimitInformation.LimitFlags = windows.JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE
	_, err = windows.SetInformationJobObject(h, windows.JobObjectExtendedLimitInformation, uintptr(unsafe.Pointer(&i)), uint32(unsafe.Sizeof(i)))
	return h, err
})

// dieWithUs: Windows ends the program when this one ends, however that happens, so that no tunnel to the car stays open.
func dieWithUs(c *exec.Cmd) {
	h, err := ourJob()
	if err == nil {
		var p windows.Handle
		if p, err = windows.OpenProcess(windows.PROCESS_SET_QUOTA|windows.PROCESS_TERMINATE, false, uint32(c.Process.Pid)); err == nil {
			err = windows.AssignProcessToJobObject(h, p)
			windows.CloseHandle(p)
		}
	}
	if err != nil {
		log.Printf("job object: %v", err)
	}
}

// stayAwake: the laptop does not go to sleep by itself while this thread lives (the screen may go dark).
func stayAwake() {
	const continuous, system = 0x80000000, 1
	windows.NewLazySystemDLL("kernel32.dll").NewProc("SetThreadExecutionState").Call(continuous | system)
}

// lockFile holds a file for one program at a time. Windows lets go of it when the program ends, however that happens.
func lockFile(path string) (func(), bool) {
	f, err := os.OpenFile(path, os.O_CREATE|os.O_RDWR, 0o600)
	if err != nil {
		return func() {}, true
	}
	err = windows.LockFileEx(windows.Handle(f.Fd()), windows.LOCKFILE_EXCLUSIVE_LOCK|windows.LOCKFILE_FAIL_IMMEDIATELY, 0, 1, 0, new(windows.Overlapped))
	if err != nil {
		f.Close()
		return nil, false
	}
	return func() { f.Close() }, true
}

func blob(b []byte) *windows.DataBlob {
	return &windows.DataBlob{Size: uint32(len(b)), Data: unsafe.SliceData(b)}
}

func take(d windows.DataBlob) []byte {
	defer windows.LocalFree(windows.Handle(unsafe.Pointer(d.Data)))
	return append([]byte{}, unsafe.Slice(d.Data, d.Size)...)
}

// protect encrypts for this Windows user on this PC (DPAPI).
func protect(b []byte) ([]byte, error) {
	var out windows.DataBlob
	if err := windows.CryptProtectData(blob(b), nil, nil, 0, nil, windows.CRYPTPROTECT_UI_FORBIDDEN, &out); err != nil {
		return nil, err
	}
	return take(out), nil
}

func unprotect(b []byte) ([]byte, error) {
	var out windows.DataBlob
	if err := windows.CryptUnprotectData(blob(b), nil, nil, 0, nil, windows.CRYPTPROTECT_UI_FORBIDDEN, &out); err != nil {
		return nil, err
	}
	return take(out), nil
}
