package vfs

import (
	"context"
	"fmt"
	"io/fs"
	"iter"
	"os"
	"path"
	"path/filepath"
	"runtime"
	"strings"
)

type ReadOnlyBackend struct {
	root  *os.Root
	path  string
	links *linkResolver
}

func NewReadOnlyBackend(name string) (*ReadOnlyBackend, error) {
	root, err := os.OpenRoot(name)
	if err != nil {
		return nil, err
	}
	return &ReadOnlyBackend{root: root, path: name, links: newLinkResolver(root, name)}, nil
}

func (b *ReadOnlyBackend) Close() error   { return b.root.Close() }
func (b *ReadOnlyBackend) ReadOnly() bool { return true }

func (b *ReadOnlyBackend) Open(_ context.Context, opts OpenOptions) (Handle, error) {
	if opts.Disposition != DispositionOpen || opts.Append {
		return nil, fs.ErrPermission
	}
	name, err := confinedPath(opts.Path)
	if err != nil {
		return nil, err
	}
	if opts.OpenReparsePoint {
		info, _, err := b.links.reparseEntry(name)
		if err != nil {
			return nil, err
		}
		if info.IsReparsePoint {
			return &reparseHandle{info: info}, nil
		}
	}
	resolved, err := b.links.resolve(name)
	if err != nil {
		return nil, err
	}
	name = b.links.rootName(resolved)
	f, err := b.root.Open(name)
	if err != nil {
		return nil, err
	}
	return &readOnlyHandle{f: f, name: filepath.Base(name), dir: resolved, links: b.links}, nil
}

func confinedPath(p string) (string, error) {
	name := strings.ReplaceAll(p, "\\", "/")
	for _, part := range strings.Split(name, "/") {
		if part == ".." || runtime.GOOS == "windows" && part != "" && part != "." && (!filepath.IsLocal(part) || strings.Contains(part, ":")) {
			return "", fs.ErrPermission
		}
	}
	name = strings.TrimLeft(path.Clean("/"+name), "/")
	if name == "" {
		name = "."
	}
	return filepath.FromSlash(name), nil
}

type readOnlyHandle struct {
	f     *os.File
	name  string
	dir   string
	links *linkResolver
}

func (h *readOnlyHandle) Read(_ context.Context, offset int64, p []byte) (int, error) {
	return h.f.ReadAt(p, offset)
}
func (h *readOnlyHandle) Write(context.Context, int64, []byte) (int, error) {
	return 0, fs.ErrPermission
}
func (h *readOnlyHandle) Close(context.Context) error { return h.f.Close() }
func (h *readOnlyHandle) Stat(context.Context) (FileInfo, error) {
	fi, err := h.f.Stat()
	if err != nil {
		return FileInfo{}, err
	}
	return statToFileInfo(h.name, fi), nil
}
func (h *readOnlyHandle) Enumerate(_ context.Context, pattern string) iter.Seq2[FileInfo, error] {
	return func(yield func(FileInfo, error) bool) {
		if _, err := h.f.Seek(0, 0); err != nil {
			yield(FileInfo{}, err)
			return
		}
		entries, err := h.f.ReadDir(-1)
		if err != nil {
			yield(FileInfo{}, err)
			return
		}
		for _, entry := range entries {
			if pattern != "" {
				matched, err := filepath.Match(pattern, entry.Name())
				if err != nil {
					yield(FileInfo{}, fmt.Errorf("vfs: bad search pattern %q: %w", pattern, err))
					return
				}
				if !matched {
					continue
				}
			}
			fi, _, err := h.links.entryInfo(h.dir, entry.Name())
			if err != nil {
				yield(FileInfo{}, err)
				return
			}
			if !yield(fi, nil) {
				return
			}
		}
	}
}
