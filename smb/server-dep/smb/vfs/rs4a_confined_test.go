package vfs

import (
	"context"
	"errors"
	"io/fs"
	"os"
	"path/filepath"
	"testing"
)

func TestConfinedBackendAccessAndWrites(t *testing.T) {
	ctx := context.Background()
	b, err := NewConfinedBackend(t.TempDir())
	if err != nil {
		t.Fatal(err)
	}
	defer b.Close()
	if _, ok := any(b).(Remover); ok {
		t.Fatal("experimental backend unexpectedly supports deletion")
	}
	h, err := b.Open(ctx, OpenOptions{Path: "file", Disposition: DispositionCreate, DesiredAccess: accessGenericRead | accessGenericWrite})
	if err != nil {
		t.Fatal(err)
	}
	if _, err := h.Write(ctx, 0, []byte("hello")); err != nil {
		t.Fatal(err)
	}
	if err := h.(Flusher).Flush(ctx); err != nil {
		t.Fatal(err)
	}
	data := make([]byte, 5)
	if _, err := h.Read(ctx, 0, data); err != nil || string(data) != "hello" {
		t.Fatalf("read: %q, %v", data, err)
	}
	size := int64(3)
	if err := h.(SetInfoer).SetInfo(ctx, &SetInfoRequest{EndOfFile: &size}); err != nil {
		t.Fatal(err)
	}
	if err := h.Close(ctx); err != nil {
		t.Fatal(err)
	}
	ro, err := b.Open(ctx, OpenOptions{Path: "file", Disposition: DispositionOpen, DesiredAccess: accessGenericRead})
	if err != nil {
		t.Fatal(err)
	}
	defer ro.Close(ctx)
	if _, err := ro.Write(ctx, 0, []byte("x")); !errors.Is(err, fs.ErrPermission) {
		t.Fatalf("write through read-only handle: %v", err)
	}
	if err := ro.(SetInfoer).SetInfo(ctx, &SetInfoRequest{EndOfFile: &size}); !errors.Is(err, fs.ErrPermission) {
		t.Fatalf("truncate through read-only handle: %v", err)
	}
	if _, err := b.Open(ctx, OpenOptions{Path: "file", Disposition: DispositionOverwrite, DesiredAccess: accessGenericRead}); !errors.Is(err, fs.ErrPermission) {
		t.Fatalf("overwrite without write access: %v", err)
	}
	if _, err := b.Open(ctx, OpenOptions{Path: "file", Disposition: DispositionOpen, DesiredAccess: accessAppendData}); !errors.Is(err, errors.ErrUnsupported) {
		t.Fatalf("append-only open: %v", err)
	}
}

func TestConfinedBackendRejectsEscapesAndHardlinks(t *testing.T) {
	ctx := context.Background()
	dir, outside := t.TempDir(), t.TempDir()
	target := filepath.Join(outside, "outside.txt")
	if err := os.WriteFile(target, []byte("safe"), 0o600); err != nil {
		t.Fatal(err)
	}
	b, err := NewConfinedBackend(dir)
	if err != nil {
		t.Fatal(err)
	}
	defer b.Close()
	for _, name := range []string{"../outside.txt", `..\outside.txt`} {
		if _, err := b.Open(ctx, OpenOptions{Path: name, Disposition: DispositionOverwrite, DesiredAccess: accessGenericWrite}); err == nil {
			t.Fatalf("accepted traversal %q", name)
		}
	}
	if err := os.Link(target, filepath.Join(dir, "hardlink")); err == nil {
		if _, err := b.Open(ctx, OpenOptions{Path: "hardlink", Disposition: DispositionOverwrite, DesiredAccess: accessGenericWrite}); !errors.Is(err, errors.ErrUnsupported) {
			t.Fatalf("hardlink overwrite: %v", err)
		}
	}
	if err := os.Symlink(outside, filepath.Join(dir, "escape")); err == nil {
		if _, err := b.Open(ctx, OpenOptions{Path: "escape/outside.txt", Disposition: DispositionOverwrite, DesiredAccess: accessGenericWrite}); err == nil {
			t.Fatal("accepted symlink escape")
		}
	}
	data, err := os.ReadFile(target)
	if err != nil || string(data) != "safe" {
		t.Fatalf("outside file changed: %q, %v", data, err)
	}
}

func TestConfinedDirectoryOpenDoesNotCreate(t *testing.T) {
	root := t.TempDir()
	b, err := NewConfinedBackend(root)
	if err != nil {
		t.Fatal(err)
	}

	defer b.Close()
	_, err = b.Open(context.Background(), OpenOptions{Path: "missing", CreateDir: true, Disposition: DispositionOpen})
	if !errors.Is(err, fs.ErrNotExist) {
		t.Fatalf("open missing directory: %v", err)
	}
	if _, err := os.Stat(filepath.Join(root, "missing")); !errors.Is(err, fs.ErrNotExist) {
		t.Fatalf("opening a missing directory created it: %v", err)
	}
}
