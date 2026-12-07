//go:build !linux && !android

package vfs

import (
	"io/fs"
	"time"
)

func localFileID(fi fs.FileInfo) uint64 {
	return 0
}

func localAllocationSize(fi fs.FileInfo) *uint64 {
	return nil
}

func accessTime(fi fs.FileInfo) time.Time {
	return fi.ModTime()
}
