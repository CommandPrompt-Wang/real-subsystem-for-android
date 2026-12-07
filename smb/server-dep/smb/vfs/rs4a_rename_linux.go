//go:build linux || android

package vfs

import (
	"syscall"
	"unsafe"
)

func renameNoReplace(oldPath, newPath string) error {
	const atFDCWD = -100
	return renameNoReplaceAt(atFDCWD, oldPath, atFDCWD, newPath)
}

func renameNoReplaceAt(oldDir int, oldPath string, newDir int, newPath string) error {
	oldName, err := syscall.BytePtrFromString(oldPath)
	if err != nil {
		return err
	}
	newName, err := syscall.BytePtrFromString(newPath)
	if err != nil {
		return err
	}
	const renameNoReplaceFlag = 1
	_, _, errno := syscall.Syscall6(syscall.SYS_RENAMEAT2, uintptr(oldDir), uintptr(unsafe.Pointer(oldName)), uintptr(newDir), uintptr(unsafe.Pointer(newName)), renameNoReplaceFlag, 0)
	if errno != 0 {
		return errno
	}
	return nil
}
