//go:build linux || android

package vfs

import (
	"context"
	"errors"
	"io/fs"
	"os"
	"path/filepath"
	"syscall"
	"testing"
)

func TestConfinedNamespaceWrites(t *testing.T) {
	ctx := context.Background()
	dir := t.TempDir()
	for _, name := range []string{"file", "existing"} {
		if err := os.WriteFile(filepath.Join(dir, name), []byte(name), 0o600); err != nil {
			t.Fatal(err)
		}
	}
	b, err := NewConfinedBackend(dir)
	if err != nil {
		t.Fatal(err)
	}
	defer b.Close()
	b.AllowNamespaceWrites = true

	opts := OpenOptions{Path: "file", Disposition: DispositionOpen, DesiredAccess: accessDelete, ShareAccess: shareRead | shareDelete}
	h, err := b.Open(ctx, opts)
	if err != nil {
		t.Fatal(err)
	}
	defer h.Close(ctx)
	renamer := h.(Renamer)
	disposition := h.(DeleteDispositionHandle)
	if err := renamer.Rename(ctx, "existing", false); !errors.Is(err, fs.ErrExist) {
		t.Fatalf("rename to existing entry: %v", err)
	}
	reader, err := b.Open(ctx, OpenOptions{Path: "file", Disposition: DispositionOpen, DesiredAccess: accessGenericRead, ShareAccess: shareDelete})
	if err != nil {
		t.Fatal(err)
	}
	if err := renamer.Rename(ctx, "moved", false); !errors.Is(err, ErrSharingViolation) {
		t.Fatalf("rename with another handle: %v", err)
	}
	if err := disposition.SetDeletePending(ctx, true); !errors.Is(err, ErrSharingViolation) {
		t.Fatalf("delete with another handle: %v", err)
	}
	if err := reader.Close(ctx); err != nil {
		t.Fatal(err)
	}
	if err := renamer.Rename(ctx, "moved", false); err != nil {
		t.Fatal(err)
	}
	opts.Path = "moved"
	if err := disposition.SetDeletePending(ctx, true); err != nil {
		t.Fatal(err)
	}
	if _, err := b.Open(ctx, opts); !errors.Is(err, ErrDeletePending) {
		t.Fatalf("open pending entry: %v", err)
	}
	if err := disposition.SetDeletePending(ctx, false); err != nil {
		t.Fatal(err)
	}
	if data, err := os.ReadFile(filepath.Join(dir, "moved")); err != nil || string(data) != "file" {
		t.Fatalf("renamed data: %q, %v", data, err)
	}
	if err := disposition.SetDeletePending(ctx, true); err != nil {
		t.Fatal(err)
	}
	if err := h.Close(ctx); err != nil {
		t.Fatal(err)
	}
	for _, name := range []string{"file", "moved"} {
		if _, err := os.Stat(filepath.Join(dir, name)); !errors.Is(err, fs.ErrNotExist) {
			t.Fatalf("entry %q still exists: %v", name, err)
		}
	}
	if data, err := os.ReadFile(filepath.Join(dir, "existing")); err != nil || string(data) != "existing" {
		t.Fatalf("existing destination changed: %q, %v", data, err)
	}
}

func TestConfinedPendingDeletionLeavesReplacementEntry(t *testing.T) {
	ctx := context.Background()
	dir := t.TempDir()
	path := filepath.Join(dir, "file")
	moved := filepath.Join(dir, "moved")
	if err := os.WriteFile(path, []byte("original"), 0o600); err != nil {
		t.Fatal(err)
	}
	b, err := NewConfinedBackend(dir)
	if err != nil {
		t.Fatal(err)
	}
	defer b.Close()
	b.AllowNamespaceWrites = true
	h, err := b.Open(ctx, OpenOptions{Path: "file", Disposition: DispositionOpen, DesiredAccess: accessDelete})
	if err != nil {
		t.Fatal(err)
	}
	defer h.Close(ctx)
	if err := h.(DeleteDispositionHandle).SetDeletePending(ctx, true); err != nil {
		t.Fatal(err)
	}
	if err := os.Rename(path, moved); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(path, []byte("replacement"), 0o600); err != nil {
		t.Fatal(err)
	}
	if err := h.Close(ctx); !errors.Is(err, fs.ErrPermission) {
		t.Fatalf("close after entry replacement: %v", err)
	}
	for name, expected := range map[string]string{path: "replacement", moved: "original"} {
		if got, err := os.ReadFile(name); err != nil || string(got) != expected {
			t.Fatalf("entry %q: got %q, %v", name, got, err)
		}
	}
}

func TestConfinedCrossDirectoryReplaceAndRemoveEmpty(t *testing.T) {
	ctx := context.Background()
	dir := t.TempDir()
	if err := os.Mkdir(filepath.Join(dir, "target"), 0o700); err != nil {
		t.Fatal(err)
	}
	for _, path := range []string{"source", "target/file"} {
		if err := os.WriteFile(filepath.Join(dir, path), []byte(path), 0o600); err != nil {
			t.Fatal(err)
		}
	}
	b, err := NewConfinedBackend(dir)
	if err != nil {
		t.Fatal(err)
	}
	defer b.Close()
	b.AllowNamespaceWrites = true
	source, err := b.Open(ctx, OpenOptions{Path: "source", Disposition: DispositionOpen, DesiredAccess: accessDelete})
	if err != nil {
		t.Fatal(err)
	}
	defer source.Close(ctx)
	target, err := b.Open(ctx, OpenOptions{Path: "target/file", Disposition: DispositionOpen, DesiredAccess: accessReadData, ShareAccess: shareDelete})
	if err != nil {
		t.Fatal(err)
	}
	rename := source.(Renamer)
	blocked := rename.Rename(ctx, "target/file", true)
	if err := target.Close(ctx); err != nil {
		t.Fatal(err)
	}
	if !errors.Is(blocked, ErrSharingViolation) {
		t.Fatalf("replacement while open: %v", blocked)
	}
	if err := rename.Rename(ctx, "target/file", true); err != nil {
		t.Fatal(err)
	}
	data, err := os.ReadFile(filepath.Join(dir, "target", "file"))
	if err != nil || string(data) != "source" {
		t.Fatalf("replacement: %q, %v", data, err)
	}
	folder, err := b.Open(ctx, OpenOptions{Path: "target", Disposition: DispositionOpen, DesiredAccess: accessDelete, CreateDir: true})
	if err != nil {
		t.Fatal(err)
	}
	defer folder.Close(ctx)
	pending := folder.(DeleteDispositionHandle)
	if err := pending.SetDeletePending(ctx, true); !errors.Is(err, syscall.ENOTEMPTY) {
		t.Fatalf("non-empty directory: %v", err)
	}
	if err := source.(DeleteDispositionHandle).SetDeletePending(ctx, true); err != nil {
		t.Fatal(err)
	}
	if err := source.Close(ctx); err != nil {
		t.Fatal(err)
	}
	if err := pending.SetDeletePending(ctx, true); err != nil {
		t.Fatal(err)
	}
	if _, err := b.Open(ctx, OpenOptions{Path: "target/new", Disposition: DispositionCreate, DesiredAccess: accessWriteData}); !errors.Is(err, ErrDeletePending) {
		t.Fatalf("create under pending directory: %v", err)
	}
	if err := folder.Close(ctx); err != nil {
		t.Fatal(err)
	}
	if _, err := os.Stat(filepath.Join(dir, "target")); !errors.Is(err, fs.ErrNotExist) {
		t.Fatalf("directory still present: %v", err)
	}
}
