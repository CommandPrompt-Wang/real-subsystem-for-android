//go:build linux || android

package vfs

import (
	"context"
	"errors"
	"io"
	"io/fs"
	"os"
	"path/filepath"
	"syscall"
	"unsafe"
)

func (h *confinedHandle) Rename(_ context.Context, newPath string, replaceIfExists bool) error {
	b := h.backend
	b.mu.Lock()
	defer b.mu.Unlock()
	if !b.AllowNamespaceWrites {
		return errors.ErrUnsupported
	}
	dest, err := confinedPath(newPath)
	if err != nil {
		return err
	}
	dest, err = b.links.resolve(dest)
	if err != nil {
		return err
	}
	if dest == "" {
		return fs.ErrPermission
	}
	if opened, ok := b.opens[h]; !ok {
		return os.ErrClosed
	} else if dest == "." || !opened.Mode().IsRegular() {
		return errors.ErrUnsupported
	}
	if h.deletePending {
		return ErrDeletePending
	}
	if err := b.checkPendingParents(dest); err != nil {
		return err
	}
	return h.withEntry(func(_ *os.Root, dir *os.File, name string) error {
		if h.path == dest {
			return nil
		}
		target, err := b.root.OpenRoot(filepath.Dir(dest))
		if err != nil {
			return err
		}
		defer target.Close()
		targetName := filepath.Base(dest)
		targetDir, err := target.Open(".")
		if err != nil {
			return err
		}
		defer targetDir.Close()
		oldFD, newFD := int(dir.Fd()), int(targetDir.Fd())
		if replaceIfExists {
			if err := b.checkRenameTarget(target, targetName); err != nil {
				return err
			}
			err = syscall.Renameat(oldFD, name, newFD, targetName)
		} else {
			err = renameNoReplaceAt(oldFD, name, newFD, targetName)
		}
		if err != nil {
			return err
		}
		h.path = dest
		h.name = targetName
		return nil
	})
}

func (b *ConfinedBackend) checkRenameTarget(parent *os.Root, name string) error {
	info, err := parent.Lstat(name)
	if errors.Is(err, fs.ErrNotExist) {
		return nil
	}
	if err != nil {
		return err
	}
	if !info.Mode().IsRegular() {
		return errors.ErrUnsupported
	}
	if err := checkSingleLink(nil, info); err != nil {
		return err
	}
	for h, opened := range b.opens {
		if os.SameFile(info, opened) {
			if h.deletePending {
				return ErrDeletePending
			}
			return ErrSharingViolation
		}
	}
	return nil
}

func (h *confinedHandle) SetDeletePending(_ context.Context, pending bool) error {
	b := h.backend
	b.mu.Lock()
	defer b.mu.Unlock()
	if !b.AllowNamespaceWrites {
		return errors.ErrUnsupported
	}
	if h.desiredAccess&(accessDelete|accessGenericAll) == 0 {
		return fs.ErrPermission
	}
	if !pending {
		h.deletePending = false
		return nil
	}
	err := h.withEntry(func(parent *os.Root, _ *os.File, name string) error {
		if !b.opens[h].IsDir() {
			return nil
		}
		f, err := parent.Open(name)
		if err != nil {
			return err
		}
		defer f.Close()
		_, err = f.ReadDir(1)
		if errors.Is(err, io.EOF) {
			return nil
		}
		if err != nil {
			return err
		}
		return syscall.ENOTEMPTY
	})
	if err != nil {
		return err
	}
	h.deletePending = true
	return nil
}

func (h *confinedHandle) removeEntry() error {
	return h.withEntry(func(_ *os.Root, dir *os.File, name string) error {
		return unlinkEntry(dir, name, h.backend.opens[h].IsDir())
	})
}

func unlinkEntry(dir *os.File, name string, isDir bool) error {
	if !isDir {
		return syscall.Unlinkat(int(dir.Fd()), name)
	}
	leaf, err := syscall.BytePtrFromString(name)
	if err != nil {
		return err
	}
	const atRemoveDir = 0x200
	_, _, errno := syscall.Syscall(syscall.SYS_UNLINKAT, dir.Fd(), uintptr(unsafe.Pointer(leaf)), atRemoveDir)
	if errno != 0 {
		return errno
	}
	return nil
}

// SetReparsePoint replaces the freshly created empty file or directory with a symbolic link.
func (h *confinedHandle) SetReparsePoint(_ context.Context, point ReparsePoint) error {
	b := h.backend
	b.mu.Lock()
	defer b.mu.Unlock()
	if !b.AllowNamespaceWrites {
		return errors.ErrUnsupported
	}
	target, err := posixLinkTarget(point, h.path)
	if err != nil {
		return err
	}
	const mask = accessWriteData | accessAppendData | accessWriteAttributes |
		accessDelete | accessGenericWrite | accessGenericAll
	err = h.withEntryAccess(mask, func(parent *os.Root, dir *os.File, name string) error {
		isDir := b.opens[h].IsDir()
		if isDir {
			f, err := parent.Open(name)
			if err != nil {
				return err
			}
			_, err = f.ReadDir(1)
			_ = f.Close()
			if err == nil {
				return syscall.ENOTEMPTY
			}
			if !errors.Is(err, io.EOF) {
				return err
			}
		} else if fi, err := h.f.Stat(); err != nil {
			return err
		} else if fi.Size() != 0 {
			return fs.ErrExist
		}
		if err := unlinkEntry(dir, name, isDir); err != nil {
			return err
		}
		if err := parent.Symlink(target, name); err != nil {
			if isDir {
				_ = parent.Mkdir(name, 0o755)
			} else if f, e := parent.OpenFile(name, os.O_CREATE|os.O_EXCL|os.O_WRONLY, 0o644); e == nil {
				_ = f.Close()
			}
			return err
		}
		return nil
	})
	return err
}

// withEntry runs under the backend lock. The export must have no independent directory writer.
func (h *confinedHandle) withEntry(op func(*os.Root, *os.File, string) error) error {
	return h.withEntryAccess(accessDelete|accessGenericAll, op)
}

func (h *confinedHandle) withEntryAccess(mask uint32, op func(*os.Root, *os.File, string) error) error {
	if h.desiredAccess&mask == 0 {
		return fs.ErrPermission
	}
	b := h.backend
	opened, ok := b.opens[h]
	if !ok {
		return os.ErrClosed
	}
	if h.path == "." || (!opened.Mode().IsRegular() && !opened.IsDir()) {
		return errors.ErrUnsupported
	}
	for other, info := range b.opens {
		if other != h && os.SameFile(opened, info) {
			return ErrSharingViolation
		}
	}

	parent, err := b.root.OpenRoot(filepath.Dir(h.path))
	if err != nil {
		return err
	}
	defer parent.Close()
	name := filepath.Base(h.path)
	current, err := parent.Lstat(name)
	if err != nil {
		return err
	}
	if !os.SameFile(opened, current) || current.Mode().Type() != opened.Mode().Type() {
		return fs.ErrPermission
	}
	if current.Mode().IsRegular() {
		if err := checkSingleLink(h.f, current); err != nil {
			return err
		}
	}
	dir, err := parent.Open(".")
	if err != nil {
		return err
	}
	defer dir.Close()
	return op(parent, dir, name)
}
