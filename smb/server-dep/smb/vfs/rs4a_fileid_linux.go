//go:build linux || android

package vfs

import (
	"io/fs"
	"syscall"
	"time"
)

func localFileID(fi fs.FileInfo) uint64 {
	if stat, ok := fi.Sys().(*syscall.Stat_t); ok {
		return stat.Ino
	}

	return 0
}

func localAllocationSize(fi fs.FileInfo) *uint64 {
	if stat, ok := fi.Sys().(*syscall.Stat_t); ok && stat.Blocks >= 0 {
		size := uint64(stat.Blocks) * 512
		return &size
	}
	return nil
}

func accessTime(fi fs.FileInfo) time.Time {
	if stat, ok := fi.Sys().(*syscall.Stat_t); ok {
		return time.Unix(stat.Atim.Unix())
	}
	return fi.ModTime()
}
