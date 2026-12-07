package vfs

import (
	"context"
	"errors"
	"io/fs"
	"os"
	"path/filepath"
	"testing"
)

func TestRS4ACreateDispositions(t *testing.T) {
	ctx := context.Background()
	b, err := NewLocalBackend(t.TempDir())
	if err != nil {
		t.Fatal(err)
	}

	if _, err := b.Open(ctx, OpenOptions{Path: "missing", Disposition: DispositionOverwrite}); !errors.Is(err, fs.ErrNotExist) {
		t.Fatalf("overwrite missing: %v", err)
	}
	for _, disp := range []uint32{DispositionCreate, DispositionSupersede, DispositionOverwrite, DispositionOverwriteIf} {
		h, err := b.Open(ctx, OpenOptions{Path: "file", Disposition: disp})
		if err != nil {
			t.Fatalf("disposition %d open: %v", disp, err)
		}
		if n, err := h.Write(ctx, 0, []byte("abc")); err != nil || n != 3 {
			t.Fatalf("disposition %d write: n=%d err=%v", disp, n, err)
		}
		if err := h.Close(ctx); err != nil {
			t.Fatal(err)
		}
	}
}

func TestRS4ARemoveNonEmptyDirectory(t *testing.T) {
	root := t.TempDir()
	dir := filepath.Join(root, "dir")
	if err := os.Mkdir(dir, 0700); err != nil {
		t.Fatal(err)
	}
	child := filepath.Join(dir, "child")
	if err := os.WriteFile(child, []byte("keep"), 0600); err != nil {
		t.Fatal(err)
	}
	b, err := NewLocalBackend(root)
	if err != nil {
		t.Fatal(err)
	}
	if err := b.Remove(context.Background(), "dir"); err == nil {
		t.Fatal("removing nonempty directory succeeded")
	}
	if got, err := os.ReadFile(child); err != nil || string(got) != "keep" {
		t.Fatalf("child changed or removed: %q, %v", got, err)
	}
}
