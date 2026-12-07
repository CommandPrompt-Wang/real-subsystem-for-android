//go:build !linux && !android && !windows

package vfs

import (
	"errors"
	"io/fs"
	"os"
	"time"
)

func nonblockingOpenFlag() int { return 0 }

func checkSingleLink(_ *os.File, _ fs.FileInfo) error { return errors.ErrUnsupported }

func setConfinedFileTimes(_ *os.File, _, _ *time.Time) error { return errors.ErrUnsupported }
