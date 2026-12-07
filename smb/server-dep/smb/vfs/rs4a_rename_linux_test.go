//go:build linux || android

package vfs

import (
	"context"
	"errors"
	"io/fs"
	"os"
	"path/filepath"
	"testing"
)

func TestRS4ACrossDirectoryRename(t *testing.T) {
	root := t.TempDir()
	for _, name := range []string{"a", "b"} {
		if err := os.Mkdir(filepath.Join(root, name), 0700); err != nil {
			t.Fatal(err)
		}
	}
	src := filepath.Join(root, "a", "from")
	dst := filepath.Join(root, "b", "to")
	if err := os.WriteFile(src, []byte("source"), 0600); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(dst, []byte("target"), 0600); err != nil {
		t.Fatal(err)
	}
	b, err := NewLocalBackend(root)
	if err != nil {
		t.Fatal(err)
	}
	handle, err := b.Open(context.Background(), OpenOptions{Path: "a/from", Disposition: DispositionOpen})
	if err != nil {
		t.Fatal(err)
	}
	defer handle.Close(context.Background())
	r := handle.(Renamer)
	if err := r.Rename(context.Background(), `b\to`, false); !errors.Is(err, fs.ErrExist) {
		t.Fatalf("collision: %v", err)
	}
	if got, _ := os.ReadFile(dst); string(got) != "target" {
		t.Fatalf("destination changed: %q", got)
	}
	if err := r.Rename(context.Background(), `b\to`, true); err != nil {
		t.Fatal(err)
	}
	if got, err := os.ReadFile(dst); err != nil || string(got) != "source" {
		t.Fatalf("destination: %q %v", got, err)
	}
	if _, err := os.Stat(src); !errors.Is(err, fs.ErrNotExist) {
		t.Fatalf("source still exists: %v", err)
	}
	if fi, err := handle.Stat(context.Background()); err != nil || fi.Name != "to" {
		t.Fatalf("handle metadata after rename: %+v %v", fi, err)
	}
	if err := r.Rename(context.Background(), `a\again`, false); err != nil {
		t.Fatal(err)
	}
	if got, err := os.ReadFile(filepath.Join(root, "a", "again")); err != nil || string(got) != "source" {
		t.Fatalf("no-replace move: %q %v", got, err)
	}
	if err := r.Rename(context.Background(), "../escape", true); !errors.Is(err, fs.ErrInvalid) {
		t.Fatalf("parent traversal: %v", err)
	}
}
