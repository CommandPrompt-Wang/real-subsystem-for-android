package vfs

import (
	"context"
	"errors"
	"io/fs"
	"os"
	"path/filepath"
	"testing"
	"time"
)

func TestConfinedSetFileTimesUsesHandle(t *testing.T) {
	ctx := context.Background()
	dir := t.TempDir()
	path := filepath.Join(dir, "file")
	moved := filepath.Join(dir, "moved")
	if err := os.WriteFile(path, []byte("original"), 0o600); err != nil {
		t.Fatal(err)
	}
	original := time.Unix(1714564800, 0)
	if err := os.Chtimes(path, original, original); err != nil {
		t.Fatal(err)
	}
	b, err := NewConfinedBackend(dir)
	if err != nil {
		t.Fatal(err)
	}
	defer b.Close()

	updated := original.Add(time.Hour)
	request := &SetInfoRequest{LastWriteTime: &updated}
	reader, err := b.Open(ctx, OpenOptions{Path: "file", Disposition: DispositionOpen, DesiredAccess: accessGenericRead})
	if err != nil {
		t.Fatal(err)
	}
	err = reader.(SetInfoer).SetInfo(ctx, request)
	if closeErr := reader.Close(ctx); closeErr != nil {
		t.Fatal(closeErr)
	}
	if !errors.Is(err, fs.ErrPermission) {
		t.Fatalf("read-only metadata update: got %v, want permission denied", err)
	}

	h, err := b.Open(ctx, OpenOptions{Path: "file", Disposition: DispositionOpen, DesiredAccess: accessWriteAttributes})
	if err != nil {
		t.Fatal(err)
	}
	defer h.Close(ctx)
	if err := os.Rename(path, moved); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(path, []byte("replacement"), 0o600); err != nil {
		t.Fatal(err)
	}
	if err := os.Chtimes(path, original, original); err != nil {
		t.Fatal(err)
	}
	if err := h.(SetInfoer).SetInfo(ctx, request); err != nil {
		t.Fatal(err)
	}
	fi, err := os.Stat(moved)
	if err != nil {
		t.Fatal(err)
	}
	if !fi.ModTime().Equal(updated) || !accessTime(fi).Equal(original) {
		t.Fatalf("moved file times: mtime=%v atime=%v", fi.ModTime(), accessTime(fi))
	}
	fi, err = os.Stat(path)
	if err != nil {
		t.Fatal(err)
	}
	if !fi.ModTime().Equal(original) {
		t.Fatalf("replacement mtime changed to %v", fi.ModTime())
	}
}
