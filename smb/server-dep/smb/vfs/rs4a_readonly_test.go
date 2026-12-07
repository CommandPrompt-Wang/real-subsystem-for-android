package vfs

import (
	"context"
	"errors"
	"io/fs"
	"os"
	"path/filepath"
	"testing"
)

func TestReadOnlyBackend(t *testing.T) {
	ctx := context.Background()
	dir := t.TempDir()
	if err := os.WriteFile(filepath.Join(dir, "test.txt"), []byte("original"), 0600); err != nil {
		t.Fatal(err)
	}
	b, err := NewReadOnlyBackend(dir)
	if err != nil {
		t.Fatal(err)
	}
	defer b.Close()
	for _, disp := range []uint32{DispositionCreate, DispositionSupersede, DispositionOverwrite, DispositionOverwriteIf, DispositionOpenIf} {
		if h, err := b.Open(ctx, OpenOptions{Path: "test.txt", Disposition: disp}); !errors.Is(err, fs.ErrPermission) {
			if h != nil {
				h.Close(ctx)
			}
			t.Fatalf("disposition %d: got %v", disp, err)
		}
	}
	h, err := b.Open(ctx, OpenOptions{Path: "test.txt", Disposition: DispositionOpen})
	if err != nil {
		t.Fatal(err)
	}
	defer h.Close(ctx)
	if _, err := h.Write(ctx, 0, []byte("changed")); !errors.Is(err, fs.ErrPermission) {
		t.Fatalf("write: got %v", err)
	}
	data := make([]byte, 8)
	if _, err := h.Read(ctx, 0, data); err != nil || string(data) != "original" {
		t.Fatalf("read: %q, %v", data, err)
	}
	if _, ok := h.(Renamer); ok {
		t.Fatal("read-only handle supports renaming")
	}
	if _, ok := h.(SetInfoer); ok {
		t.Fatal("read-only handle supports modifying metadata")
	}
	if _, ok := any(b).(Remover); ok {
		t.Fatal("read-only backend supports deletion")
	}
	root, err := b.Open(ctx, OpenOptions{Disposition: DispositionOpen, CreateDir: true})
	if err != nil {
		t.Fatal(err)
	}
	defer root.Close(ctx)
	for i := 0; i < 2; i++ {
		count := 0
		for _, err := range root.Enumerate(ctx, "*") {
			if err != nil {
				t.Fatal(err)
			}
			count++
		}
		if count != 1 {
			t.Fatalf("enumeration %d returned %d entries", i, count)
		}
	}
}

func TestReadOnlyBackendRejectsEscape(t *testing.T) {
	dir, outside := t.TempDir(), t.TempDir()
	if err := os.WriteFile(filepath.Join(outside, "secret.txt"), []byte("outside"), 0600); err != nil {
		t.Fatal(err)
	}
	if err := os.Symlink(outside, filepath.Join(dir, "escape")); err != nil {
		t.Skipf("symlinks unavailable: %v", err)
	}
	b, err := NewReadOnlyBackend(dir)
	if err != nil {
		t.Fatal(err)
	}
	defer b.Close()
	for _, name := range []string{"../secret.txt", `..\secret.txt`, "escape/secret.txt"} {
		h, err := b.Open(context.Background(), OpenOptions{Path: name, Disposition: DispositionOpen})
		if err == nil {
			h.Close(context.Background())
			t.Fatalf("opened escaped path %q", name)
		}
	}
}
