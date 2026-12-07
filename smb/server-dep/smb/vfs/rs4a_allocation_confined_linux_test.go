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

func TestConfinedZeroAllocationRequiresWriteAccess(t *testing.T) {
	ctx := context.Background()
	dir := t.TempDir()
	path := filepath.Join(dir, "allocation")
	if err := os.WriteFile(path, []byte("safe"), 0600); err != nil {
		t.Fatal(err)
	}
	b, err := NewConfinedBackend(dir)
	if err != nil {
		t.Fatal(err)
	}
	defer b.Close()
	h, err := b.Open(ctx, OpenOptions{Path: "allocation", Disposition: DispositionOpen, DesiredAccess: accessGenericRead})
	if err != nil {
		t.Fatal(err)
	}
	defer h.Close(ctx)
	if err := h.(AllocationSizer).SetAllocationSize(ctx, 0); !errors.Is(err, fs.ErrPermission) {
		t.Fatalf("zero allocation without write access: %v", err)
	}
	data, err := os.ReadFile(path)
	if err != nil || string(data) != "safe" {
		t.Fatalf("read-only allocation changed file: %q, %v", data, err)
	}
}
