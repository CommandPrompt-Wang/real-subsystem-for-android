//go:build linux || android

package vfs

import "golang.org/x/sys/unix"

func renameNoReplace(oldPath, newPath string) error {
	return renameNoReplaceAt(unix.AT_FDCWD, oldPath, unix.AT_FDCWD, newPath)
}

func renameNoReplaceAt(oldDir int, oldPath string, newDir int, newPath string) error {
	return unix.Renameat2(oldDir, oldPath, newDir, newPath, unix.RENAME_NOREPLACE)
}
