package vfs

import (
	"path/filepath"
	"testing"
)

func TestRS4AWindowsPathSeparators(t *testing.T) {
	root := t.TempDir()
	backend := LocalBackend{Root: root}
	got := backend.fullPath(`folder\file.txt`)
	want := filepath.Join(root, "folder", "file.txt")
	if got != want {
		t.Fatalf("got %q, want %q", got, want)
	}
}
