package vfs

import (
	"errors"
	"io/fs"
	"os"
	"syscall"
	"time"
)

func nonblockingOpenFlag() int { return 0 }

func checkSingleLink(f *os.File, _ fs.FileInfo) error {
	var info syscall.ByHandleFileInformation
	if err := syscall.GetFileInformationByHandle(syscall.Handle(f.Fd()), &info); err != nil {
		return err
	}
	if info.NumberOfLinks != 1 {
		return errors.ErrUnsupported
	}
	return nil
}

func setConfinedFileTimes(_ *os.File, _, _ *time.Time) error { return errors.ErrUnsupported }
