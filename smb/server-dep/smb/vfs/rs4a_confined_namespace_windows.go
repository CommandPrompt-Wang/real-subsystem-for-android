package vfs

import (
	"context"
	"errors"
	"io"
	"io/fs"
	"os"
	"path/filepath"
	"syscall"
	"time"
	"unsafe"
)

var (
	kernelFiles        = syscall.NewLazyDLL("kernel32.dll")
	reopenFile         = kernelFiles.NewProc("ReOpenFile")
	setFileInformation = kernelFiles.NewProc("SetFileInformationByHandle")
	ntFileInfo         = syscall.NewLazyDLL("ntdll.dll").NewProc("NtSetInformationFile")
	ntStatusToError    = syscall.NewLazyDLL("ntdll.dll").NewProc("RtlNtStatusToDosError")
)

func reopenFor(file *os.File, access uintptr) (syscall.Handle, error) {
	const backupSemantics = 0x02000000
	handle, _, err := reopenFile.Call(file.Fd(), access,
		syscall.FILE_SHARE_READ|syscall.FILE_SHARE_WRITE|syscall.FILE_SHARE_DELETE, backupSemantics)
	if syscall.Handle(handle) == syscall.InvalidHandle {
		return 0, err
	}
	return syscall.Handle(handle), nil
}

func changeFileInformation(handle syscall.Handle, class uintptr, data unsafe.Pointer, size uintptr) error {
	ok, _, err := setFileInformation.Call(uintptr(handle), class, uintptr(data), size)
	if ok == 0 {
		return err
	}
	return nil
}

// Caller holds the backend lock.
func (h *confinedHandle) namespaceHandle() (syscall.Handle, error) {
	if !h.backend.AllowNamespaceWrites {
		return 0, errors.ErrUnsupported
	}
	if h.path == "." || h.desiredAccess&(accessDelete|accessGenericAll) == 0 {
		return 0, fs.ErrPermission
	}
	opened, ok := h.backend.opens[h]
	if !ok {
		return 0, os.ErrClosed
	}
	current, err := h.backend.root.Lstat(h.path)
	if err != nil {
		return 0, err
	}
	if !os.SameFile(opened, current) {
		return 0, fs.ErrPermission
	}
	for other, info := range h.backend.opens {
		if other != h && os.SameFile(opened, info) && other.shareAccess&shareDelete == 0 {
			return 0, ErrSharingViolation
		}
	}
	const deleteAccess = 0x10000
	return reopenFor(h.f, deleteAccess)
}

func (h *confinedHandle) Rename(_ context.Context, path string, replace bool) error {
	b := h.backend
	b.mu.Lock()
	defer b.mu.Unlock()
	if h.deletePending {
		return ErrDeletePending
	}
	dest, err := confinedPath(path)
	if err != nil {
		return err
	}
	dest, err = b.links.resolve(dest)
	if err != nil {
		return err
	}
	if dest == "." || dest == "" {
		return fs.ErrPermission
	}
	if err := b.checkPendingParents(dest); err != nil {
		return err
	}
	source, err := h.namespaceHandle()
	if err != nil {
		return err
	}
	defer syscall.CloseHandle(source)
	parent, err := b.root.Open(filepath.Dir(dest))
	if err != nil {
		return err
	}
	defer parent.Close()
	name, err := syscall.UTF16FromString(filepath.Base(dest))
	if err != nil || len(name) > 256 {
		return fs.ErrInvalid
	}
	info := struct {
		Replace uint32
		Parent  syscall.Handle
		Length  uint32
		Name    [256]uint16
	}{Parent: syscall.Handle(parent.Fd()), Length: uint32(2 * (len(name) - 1))}
	if replace {
		info.Replace = 1
	}
	copy(info.Name[:], name)
	const fileRenameInformation = 10
	var result struct {
		Status      uintptr
		Information uintptr
	}
	size := unsafe.Offsetof(info.Name) + uintptr(info.Length)
	status, _, _ := ntFileInfo.Call(uintptr(source), uintptr(unsafe.Pointer(&result)),
		uintptr(unsafe.Pointer(&info)), size, fileRenameInformation)
	if int32(status) < 0 {
		code, _, _ := ntStatusToError.Call(status)
		return syscall.Errno(code)
	}
	h.path = dest
	h.name = filepath.Base(dest)
	return nil
}

func (h *confinedHandle) SetDeletePending(_ context.Context, pending bool) error {
	h.backend.mu.Lock()
	defer h.backend.mu.Unlock()
	if opened := h.backend.opens[h]; opened != nil && opened.IsDir() {
		if !h.backend.AllowNamespaceWrites || h.path == "." || h.desiredAccess&(accessDelete|accessGenericAll) == 0 {
			return fs.ErrPermission
		}
		if pending {
			dir, err := h.backend.root.Open(h.path)
			if err != nil {
				return err
			}
			defer dir.Close()
			actual, err := dir.Stat()
			if err != nil {
				return err
			}
			if !os.SameFile(opened, actual) {
				return fs.ErrPermission
			}
			if _, err := dir.ReadDir(1); !errors.Is(err, io.EOF) {
				if err != nil {
					return err
				}
				return syscall.Errno(145)
			}
		}
		h.deletePending = pending
		return nil
	}
	handle, err := h.namespaceHandle()
	if err != nil {
		return err
	}
	defer syscall.CloseHandle(handle)
	var deleteFile byte
	if pending {
		deleteFile = 1
	}
	const dispositionInfo = 4
	if err := changeFileInformation(handle, dispositionInfo, unsafe.Pointer(&deleteFile), 1); err != nil {
		return err
	}
	h.deletePending = pending
	return nil
}

func (h *confinedHandle) removeEntry() error {
	opened := h.backend.opens[h]
	// Windows finishes removing regular files after the disposition handle closes.
	if !opened.IsDir() {
		return nil
	}
	parent, err := h.backend.root.OpenRoot(filepath.Dir(h.path))
	if err != nil {
		return err
	}
	defer parent.Close()
	name := filepath.Base(h.path)
	actual, err := parent.Lstat(name)
	if err != nil {
		return err
	}
	if !os.SameFile(opened, actual) || !actual.IsDir() {
		return fs.ErrPermission
	}
	return parent.Remove(name)
}

func setConfinedBasic(file *os.File, req *SetInfoRequest) error {
	var info struct {
		Creation, Access, Write, Change int64
		Attributes                      uint32
	}
	convert := func(value *time.Time) int64 {
		if value == nil {
			return 0
		}
		return (value.Unix()+11644473600)*10000000 + int64(value.Nanosecond())/100
	}
	info.Creation = convert(req.CreationTime)
	info.Access = convert(req.LastAccessTime)
	info.Write = convert(req.LastWriteTime)
	info.Change = convert(req.ChangeTime)
	if req.Attributes != nil {
		// User-settable DOS attributes only. Directory is intrinsic to the object.
		const mutable = 0x01 | 0x02 | 0x04 | 0x20 | 0x80 | 0x100 | 0x2000
		info.Attributes = *req.Attributes & mutable
	}
	if info.Creation == 0 && info.Access == 0 && info.Write == 0 && info.Change == 0 && info.Attributes == 0 {
		return nil
	}
	const writeAttributes = 0x100
	handle, err := reopenFor(file, writeAttributes)
	if err != nil {
		return err
	}
	defer syscall.CloseHandle(handle)
	const basicInfo = 0
	return changeFileInformation(handle, basicInfo, unsafe.Pointer(&info), unsafe.Sizeof(info))
}
