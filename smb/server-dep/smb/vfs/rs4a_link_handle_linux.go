//go:build linux || android

package vfs

import (
	"context"
	"errors"
	"io/fs"
	"path"
	"path/filepath"
	"syscall"
)

// confinedLinkHandle is an open symbolic link itself, which may be renamed or deleted.
type confinedLinkHandle struct {
	reparseHandle
	backend       *ConfinedBackend
	path          string
	access        uint32
	deletePending bool
}

func (b *ConfinedBackend) newLinkHandle(name string, info FileInfo, opts OpenOptions) Handle {
	h := &confinedLinkHandle{reparseHandle: reparseHandle{info: info}, backend: b, path: filepath.ToSlash(name), access: opts.DesiredAccess}
	if parent, err := b.links.resolve(path.Dir(h.path)); err == nil && parent != "" {
		h.path = parent + "/" + path.Base(h.path)
	}
	return h
}

func (h *confinedLinkHandle) SetDeletePending(_ context.Context, pending bool) error {
	b := h.backend
	b.mu.Lock()
	defer b.mu.Unlock()
	if !b.AllowNamespaceWrites {
		return errors.ErrUnsupported
	}
	if pending && h.access&(accessDelete|accessGenericAll) == 0 {
		return fs.ErrPermission
	}
	h.deletePending = pending
	return nil
}

func (h *confinedLinkHandle) Close(context.Context) error {
	b := h.backend
	b.mu.Lock()
	defer b.mu.Unlock()
	if !h.deletePending {
		return nil
	}
	h.deletePending = false
	return b.root.Remove(filepath.FromSlash(h.path))
}

func (h *confinedLinkHandle) Rename(_ context.Context, newPath string, replaceIfExists bool) error {
	b := h.backend
	b.mu.Lock()
	defer b.mu.Unlock()
	if !b.AllowNamespaceWrites {
		return errors.ErrUnsupported
	}
	if h.access&(accessDelete|accessGenericAll) == 0 {
		return fs.ErrPermission
	}
	dest, err := confinedPath(newPath)
	if err != nil {
		return err
	}
	dest = filepath.ToSlash(dest)
	if dest == "." {
		return fs.ErrPermission
	}
	parent, err := b.links.resolve(path.Dir(dest))
	if err != nil {
		return err
	}
	destDir := b.links.rootName(parent)
	destName := path.Base(dest)
	if destDir+"/"+destName == h.path || parent == "" && destName == h.path {
		return nil
	}
	if err := b.checkPendingParents(filepath.FromSlash(path.Join(destDir, destName))); err != nil {
		return err
	}

	srcRoot, err := b.root.OpenRoot(filepath.FromSlash(path.Dir(h.path)))
	if err != nil {
		return err
	}
	defer srcRoot.Close()
	srcDir, err := srcRoot.Open(".")
	if err != nil {
		return err
	}
	defer srcDir.Close()
	dstRoot, err := b.root.OpenRoot(filepath.FromSlash(destDir))
	if err != nil {
		return err
	}
	defer dstRoot.Close()
	dstDir, err := dstRoot.Open(".")
	if err != nil {
		return err
	}
	defer dstDir.Close()

	srcName := path.Base(h.path)
	if info, err := srcRoot.Lstat(srcName); err != nil {
		return err
	} else if info.Mode()&fs.ModeSymlink == 0 {
		return fs.ErrPermission
	}
	if replaceIfExists {
		if info, err := dstRoot.Lstat(destName); err == nil {
			if info.Mode()&fs.ModeSymlink == 0 {
				return errors.ErrUnsupported
			}
		} else if !errors.Is(err, fs.ErrNotExist) {
			return err
		}
		err = syscall.Renameat(int(srcDir.Fd()), srcName, int(dstDir.Fd()), destName)
	} else {
		err = renameNoReplaceAt(int(srcDir.Fd()), srcName, int(dstDir.Fd()), destName)
	}
	if err != nil {
		return err
	}
	h.path = path.Join(destDir, destName)
	if destDir == "." {
		h.path = destName
	}
	return nil
}
