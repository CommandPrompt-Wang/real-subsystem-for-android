//go:build linux || android

package vfs

import (
	"errors"
	"io/fs"
	"os"
	"syscall"
	"time"
	"unsafe"
)

func nonblockingOpenFlag() int { return syscall.O_NONBLOCK }

func checkSingleLink(_ *os.File, fi fs.FileInfo) error {
	st, ok := fi.Sys().(*syscall.Stat_t)
	if !ok || st.Nlink != 1 {
		return errors.ErrUnsupported
	}
	return nil
}

func setConfinedFileTimes(f *os.File, accessTime, writeTime *time.Time) error {
	const (
		atEmptyPath = 0x1000
		utimeOmit   = (1 << 30) - 2
	)
	var times [2]syscall.Timespec
	for i, t := range [2]*time.Time{accessTime, writeTime} {
		if t == nil {
			times[i].Nsec = utimeOmit
			continue
		}
		times[i] = syscall.NsecToTimespec(t.UnixNano())
		if !time.Unix(times[i].Unix()).Equal(*t) {
			return fs.ErrInvalid
		}
	}
	conn, err := f.SyscallConn()
	if err != nil {
		return err
	}

	var errno syscall.Errno
	// Use the live descriptor so a path change cannot redirect the update.
	var emptyPath byte
	err = conn.Control(func(fd uintptr) {
		_, _, errno = syscall.Syscall6(syscall.SYS_UTIMENSAT, fd, uintptr(unsafe.Pointer(&emptyPath)),
			uintptr(unsafe.Pointer(&times[0])), atEmptyPath, 0, 0)
	})
	if err != nil {
		return err
	}
	if errno != 0 {
		return errno
	}
	return nil
}
