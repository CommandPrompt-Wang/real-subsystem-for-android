package vfs

import (
	"context"
	"errors"
	"io/fs"
	"os"
	"path/filepath"
	"testing"
)

func TestDirectoryOpenDispositions(t *testing.T) {
	root := t.TempDir()
	b, err := NewLocalBackend(root)
	if err != nil {
		t.Fatal(err)
	}
	open := func(name string, disposition uint32) error {
		h, err := b.Open(context.Background(), OpenOptions{Path: name, Disposition: disposition, CreateDir: true})
		if err == nil {
			return h.Close(context.Background())
		}
		return err
	}
	if err := open("missing", DispositionOpen); !errors.Is(err, fs.ErrNotExist) {
		t.Fatalf("opening missing directory: %v", err)
	}
	if _, err := os.Stat(filepath.Join(root, "missing")); !errors.Is(err, fs.ErrNotExist) {
		t.Fatalf("opening directory created it: %v", err)
	}
	if err := open("dir", DispositionCreate); err != nil {
		t.Fatal(err)
	}
	if err := open("dir", DispositionCreate); !errors.Is(err, fs.ErrExist) {
		t.Fatalf("creating existing directory: %v", err)
	}
	if err := open("dir", DispositionOpenIf); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(filepath.Join(root, "file"), []byte("fixture"), 0o600); err != nil {
		t.Fatal(err)
	}
	if err := open("file", DispositionOpenIf); err == nil {
		t.Fatal("opening a file as a directory succeeded")
	}
	if err := open("dir", DispositionOverwrite); !errors.Is(err, fs.ErrInvalid) {
		t.Fatalf("overwriting a directory: %v", err)
	}
}
