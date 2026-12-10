package vfs

import (
	"context"
	"errors"
	"fmt"
	"io/fs"
	"os"
	"path/filepath"
	"runtime"
	"sync"
)

const (
	accessReadData        uint32 = 0x00000001
	accessWriteData       uint32 = 0x00000002
	accessAppendData      uint32 = 0x00000004
	accessExecute         uint32 = 0x00000020
	accessWriteAttributes uint32 = 0x00000100
	accessDelete          uint32 = 0x00010000
	accessGenericAll      uint32 = 0x10000000
	accessGenericExecute  uint32 = 0x20000000
	accessGenericRead     uint32 = 0x80000000
	accessGenericWrite    uint32 = 0x40000000
	shareRead             uint32 = 1
	shareWrite            uint32 = 2
	shareDelete           uint32 = 4
)

var ErrSharingViolation = errors.New("vfs: sharing violation")
var ErrDeletePending = errors.New("vfs: delete pending")

// ConfinedBackend is an experimental partial backend, not a complete Windows filesystem.
type ConfinedBackend struct {
	// AllowNamespaceWrites enables rename and deletion for an isolated export.
	// Set this before serving any requests.
	AllowNamespaceWrites bool

	root  *os.Root
	path  string
	links *linkResolver
	mu    sync.Mutex
	opens map[*confinedHandle]fs.FileInfo
}

func NewConfinedBackend(name string) (*ConfinedBackend, error) {
	root, err := os.OpenRoot(name)
	if err != nil {
		return nil, err
	}
	return &ConfinedBackend{root: root, path: name, links: newLinkResolver(root, name), opens: make(map[*confinedHandle]fs.FileInfo)}, nil
}

func (b *ConfinedBackend) Close() error { return b.root.Close() }

func (b *ConfinedBackend) Open(_ context.Context, opts OpenOptions) (Handle, error) {
	b.mu.Lock()
	defer b.mu.Unlock()
	name, err := confinedPath(opts.Path)
	if err != nil {
		return nil, err
	}
	if opts.OpenReparsePoint && opts.Disposition != DispositionOpen && !b.AllowNamespaceWrites {
		return nil, errors.ErrUnsupported
	}
	if opts.OpenReparsePoint && opts.Disposition == DispositionOpen {
		info, _, err := b.links.reparseEntry(name)
		if err != nil {
			return nil, err
		}
		if info.IsReparsePoint && (info.IsDir || !opts.CreateDir) {
			const writeAccess = accessWriteData | accessAppendData | accessWriteAttributes | accessGenericWrite | accessGenericAll
			if opts.DesiredAccess&writeAccess != 0 || opts.DesiredAccess&accessDelete != 0 && !b.AllowNamespaceWrites {
				return nil, fs.ErrPermission
			}
			return b.newLinkHandle(name, info, opts), nil
		}
	}
	resolved, err := b.links.resolve(name)
	if err != nil {
		return nil, err
	}
	name = b.links.rootName(resolved)
	if err := b.checkPendingParents(name); err != nil {
		return nil, err
	}
	canRead := opts.DesiredAccess&(accessReadData|accessGenericRead|accessGenericAll) != 0
	canWrite := opts.DesiredAccess&(accessWriteData|accessGenericWrite|accessGenericAll) != 0
	if opts.ShareAccess & ^uint32(shareRead|shareWrite|shareDelete) != 0 {
		return nil, fs.ErrInvalid
	}
	if opts.Append || (opts.DesiredAccess&accessAppendData != 0 && !canWrite) {
		return nil, errors.ErrUnsupported
	}
	if opts.CreateDir {
		switch opts.Disposition {
		case DispositionOpen:
		case DispositionCreate:
			if err := b.root.Mkdir(name, 0o755); err != nil {
				return nil, err
			}
		case DispositionOpenIf:
			if err := b.root.Mkdir(name, 0o755); err != nil && !errors.Is(err, fs.ErrExist) {
				return nil, err
			}
		default:
			return nil, fs.ErrInvalid
		}
		f, err := b.root.Open(name)
		if err != nil {
			return nil, err
		}
		fi, err := f.Stat()
		if err != nil || !fi.IsDir() {
			_ = f.Close()
			if err != nil {
				return nil, err
			}
			return nil, fs.ErrInvalid
		}
		if err := b.checkShare(fi, opts); err != nil {
			_ = f.Close()
			return nil, err
		}
		h := &confinedHandle{readOnlyHandle: &readOnlyHandle{f: f, name: filepath.Base(name), dir: resolved, links: b.links}, backend: b, desiredAccess: opts.DesiredAccess, shareAccess: opts.ShareAccess, path: name}
		b.opens[h] = fi
		return h, nil
	}

	flags := nonblockingOpenFlag()
	switch {
	case canRead && canWrite:
		flags |= os.O_RDWR
	case canWrite:
		flags |= os.O_WRONLY
	}
	truncate := false
	switch opts.Disposition {
	case DispositionOpen:
	case DispositionCreate:
		flags |= os.O_CREATE | os.O_EXCL
	case DispositionOpenIf:
		flags |= os.O_CREATE
	case DispositionSupersede, DispositionOverwrite, DispositionOverwriteIf:
		if !canWrite {
			return nil, fs.ErrPermission
		}
		truncate = true
		if opts.Disposition != DispositionOverwrite {
			flags |= os.O_CREATE
		}
	default:
		return nil, fs.ErrInvalid
	}
	f, err := b.root.OpenFile(name, flags, 0o644)
	if err != nil {
		return nil, err
	}
	fi, err := f.Stat()
	if err == nil && !fi.Mode().IsRegular() && !fi.IsDir() {
		err = errors.ErrUnsupported
	}
	if err == nil && fi.Mode().IsRegular() {
		err = checkSingleLink(f, fi)
	}
	if err == nil {
		err = b.checkShare(fi, opts)
	}
	if err == nil && truncate {
		if !fi.Mode().IsRegular() {
			err = fs.ErrInvalid
		} else {
			err = f.Truncate(0)
		}
	}
	if err != nil {
		_ = f.Close()
		return nil, fmt.Errorf("confined open: %w", err)
	}
	h := &confinedHandle{
		readOnlyHandle: &readOnlyHandle{f: f, name: filepath.Base(name), dir: resolved, links: b.links},
		canRead:        canRead, canWrite: canWrite,
		backend: b, desiredAccess: opts.DesiredAccess, shareAccess: opts.ShareAccess, path: name,
	}
	b.opens[h] = fi
	return h, nil
}

func sharingAccess(access uint32) uint32 {
	var wanted uint32
	if access&(accessReadData|accessExecute|accessGenericRead|accessGenericExecute|accessGenericAll) != 0 {
		wanted |= shareRead
	}
	if access&(accessWriteData|accessAppendData|accessGenericWrite|accessGenericAll) != 0 {
		wanted |= shareWrite
	}
	if access&(accessDelete|accessGenericAll) != 0 {
		wanted |= shareDelete
	}
	return wanted
}

func (b *ConfinedBackend) checkShare(fi fs.FileInfo, opts OpenOptions) error {
	wanted := sharingAccess(opts.DesiredAccess)
	for h, existing := range b.opens {
		if !os.SameFile(fi, existing) {
			continue
		}
		if h.deletePending {
			return ErrDeletePending
		}
		other := sharingAccess(h.desiredAccess)
		if wanted != 0 && other != 0 &&
			(wanted&^h.shareAccess != 0 || other&^opts.ShareAccess != 0) {
			return ErrSharingViolation
		}
	}
	return nil
}

func (b *ConfinedBackend) checkPendingParents(name string) error {
	for h, opened := range b.opens {
		if !h.deletePending || !opened.IsDir() {
			continue
		}
		for parent := filepath.Dir(name); parent != "."; parent = filepath.Dir(parent) {
			info, err := b.root.Stat(parent)
			if errors.Is(err, fs.ErrNotExist) {
				continue
			}
			if err != nil {
				return err
			}
			if os.SameFile(opened, info) {
				return ErrDeletePending
			}
		}
	}
	return nil
}

type confinedHandle struct {
	*readOnlyHandle
	canRead       bool
	canWrite      bool
	backend       *ConfinedBackend
	desiredAccess uint32
	shareAccess   uint32
	path          string
	deletePending bool
}

func (h *confinedHandle) Close(_ context.Context) error {
	h.backend.mu.Lock()
	defer h.backend.mu.Unlock()
	var deleteErr error
	if h.deletePending {
		deleteErr = h.removeEntry()
		h.deletePending = false
	}
	delete(h.backend.opens, h)
	return errors.Join(deleteErr, h.f.Close())
}

func (h *confinedHandle) Read(ctx context.Context, offset int64, p []byte) (int, error) {
	if !h.canRead {
		return 0, fs.ErrPermission
	}
	return h.readOnlyHandle.Read(ctx, offset, p)
}

func (h *confinedHandle) Write(_ context.Context, offset int64, p []byte) (int, error) {
	if !h.canWrite {
		return 0, fs.ErrPermission
	}
	return h.f.WriteAt(p, offset)
}

func (h *confinedHandle) Flush(context.Context) error { return h.f.Sync() }

func (h *confinedHandle) SetInfo(_ context.Context, req *SetInfoRequest) error {
	if runtime.GOOS == "windows" && req.EndOfFile == nil &&
		(req.CreationTime != nil || req.LastAccessTime != nil || req.LastWriteTime != nil || req.ChangeTime != nil || req.Attributes != nil) {
		if h.desiredAccess&(accessWriteAttributes|accessGenericWrite|accessGenericAll) == 0 {
			return fs.ErrPermission
		}
		return setConfinedBasic(h.f, req)
	}

	if req.CreationTime != nil || req.ChangeTime != nil || req.Attributes != nil {
		return errors.ErrUnsupported
	}
	if req.LastAccessTime != nil || req.LastWriteTime != nil {
		if req.EndOfFile != nil {
			return fs.ErrInvalid
		}
		if h.desiredAccess&(accessWriteAttributes|accessGenericWrite|accessGenericAll) == 0 {
			return fs.ErrPermission
		}
		return setConfinedFileTimes(h.f, req.LastAccessTime, req.LastWriteTime)
	}
	if req.EndOfFile != nil {
		if !h.canWrite {
			return fs.ErrPermission
		}
		return h.f.Truncate(*req.EndOfFile)
	}
	return nil
}
