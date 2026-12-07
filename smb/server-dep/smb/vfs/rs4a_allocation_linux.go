//go:build linux || android

package vfs

import (
	"context"
	"errors"
	"fmt"
	"io/fs"
	"math"
	"os"
	"syscall"
)

func (h *localHandle) SetAllocationSize(_ context.Context, size int64) error {
	return setAllocationSize(h.f, size)
}

func (h *confinedHandle) SetAllocationSize(_ context.Context, size int64) error {
	if !h.canWrite {
		return fs.ErrPermission
	}
	return setAllocationSize(h.f, size)
}

func setAllocationSize(f *os.File, size int64) error {
	fi, err := f.Stat()
	if err != nil {
		return err
	}
	if !fi.Mode().IsRegular() || size < 0 {
		return syscall.EINVAL
	}
	if size == 0 {
		return f.Truncate(0)
	}
	var fs syscall.Statfs_t
	if err := syscall.Fstatfs(int(f.Fd()), &fs); err != nil {
		return err
	}
	block := int64(fs.Bsize)
	if block <= 0 || size > math.MaxInt64-(block-1) {
		return syscall.EINVAL
	}
	aligned := (size + block - 1) / block * block
	stat, ok := fi.Sys().(*syscall.Stat_t)
	if !ok {
		return fmt.Errorf("cannot determine allocated blocks")
	}
	if size < fi.Size() || stat.Blocks > aligned/512 {
		return errors.ErrUnsupported
	}
	if aligned == 0 {
		return nil
	}
	const fallocKeepSize = 1
	return syscall.Fallocate(int(f.Fd()), fallocKeepSize, 0, aligned)
}
