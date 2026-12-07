//go:build linux || android

package vfs

import (
	"context"
	"errors"
	"os"
	"path/filepath"
	"syscall"
	"testing"
)

func TestRS4AAllocationKeepsEOF(t *testing.T) {
	f, err := os.OpenFile(filepath.Join(t.TempDir(), "allocation"), os.O_CREATE|os.O_RDWR, 0600)
	if err != nil {
		t.Fatal(err)
	}

	defer f.Close()
	if _, err := f.WriteString("hello"); err != nil {
		t.Fatal(err)
	}
	h := &localHandle{f: f}
	if err := h.SetAllocationSize(context.Background(), 16384); err != nil {
		t.Fatal(err)
	}
	fi, err := f.Stat()
	if err != nil {
		t.Fatal(err)
	}
	if fi.Size() != 5 || fi.Sys().(*syscall.Stat_t).Blocks*512 < 16384 {
		t.Fatalf("EOF=%d allocated=%d", fi.Size(), fi.Sys().(*syscall.Stat_t).Blocks*512)
	}
	reported, err := h.Stat(context.Background())
	if err != nil || reported.Size != 5 || reported.AllocatedSize() != uint64(fi.Sys().(*syscall.Stat_t).Blocks*512) {
		t.Fatalf("reported=%+v err=%v", reported, err)
	}
	data := make([]byte, 5)
	if _, err := f.ReadAt(data, 0); err != nil || string(data) != "hello" {
		t.Fatalf("data=%q err=%v", data, err)
	}
	if err := h.SetAllocationSize(context.Background(), 1); !errors.Is(err, errors.ErrUnsupported) {
		t.Fatalf("shrinking allocation should be rejected: %v", err)
	}
	if err := h.SetAllocationSize(context.Background(), 0); err != nil {
		t.Fatalf("zero allocation: %v", err)
	}
	fi, err = f.Stat()
	if err != nil || fi.Size() != 0 || fi.Sys().(*syscall.Stat_t).Blocks != 0 {
		t.Fatalf("zero allocation: info=%v err=%v", fi, err)
	}
}
