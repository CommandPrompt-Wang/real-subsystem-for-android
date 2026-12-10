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

func writableLinkBackend(t *testing.T) (*ConfinedBackend, string) {
	t.Helper()
	root := t.TempDir()
	b, err := NewConfinedBackend(root)
	if err != nil {
		t.Fatal(err)
	}
	b.AllowNamespaceWrites = true
	t.Cleanup(func() { b.Close() })
	return b, root
}

const linkWriteAccess = accessWriteAttributes | accessDelete

func TestSetReparsePointCreatesSymlink(t *testing.T) {
	b, root := writableLinkBackend(t)
	ctx := context.Background()
	writeFile(t, filepath.Join(root, "sub", "inner.txt"), "inner")

	h, err := b.Open(ctx, OpenOptions{Path: `sub\link`, Disposition: DispositionCreate, OpenReparsePoint: true, DesiredAccess: linkWriteAccess})
	if err != nil {
		t.Fatal(err)
	}
	if err := h.(ReparsePointSetter).SetReparsePoint(ctx, ReparsePoint{Target: `inner.txt`, Relative: true}); err != nil {
		t.Fatal(err)
	}
	h.Close(ctx)
	if got, err := os.Readlink(filepath.Join(root, "sub", "link")); err != nil || got != "inner.txt" {
		t.Fatalf("readlink = %q, %v", got, err)
	}

	d, err := b.Open(ctx, OpenOptions{Path: "dirlink", Disposition: DispositionCreate, CreateDir: true, OpenReparsePoint: true, DesiredAccess: linkWriteAccess})
	if err != nil {
		t.Fatal(err)
	}
	if err := d.(ReparsePointSetter).SetReparsePoint(ctx, ReparsePoint{Target: `sub`, Relative: true}); err != nil {
		t.Fatal(err)
	}
	d.Close(ctx)
	if fi, err := os.Lstat(filepath.Join(root, "dirlink")); err != nil || fi.Mode()&fs.ModeSymlink == 0 {
		t.Fatalf("dirlink not a symlink: %v %v", fi, err)
	}
}

func TestSetReparsePointAcceptsDirectoryAddAccess(t *testing.T) {
	b, root := writableLinkBackend(t)
	ctx := context.Background()
	if err := os.Mkdir(filepath.Join(root, "sub"), 0o755); err != nil {
		t.Fatal(err)
	}

	d, err := b.Open(ctx, OpenOptions{
		Path: "dirlink", Disposition: DispositionCreate, CreateDir: true,
		OpenReparsePoint: true, DesiredAccess: accessAppendData,
	})
	if err != nil {
		t.Fatal(err)
	}
	if err := d.(ReparsePointSetter).SetReparsePoint(ctx, ReparsePoint{Target: `sub`, Relative: true}); err != nil {
		t.Fatal(err)
	}
	d.Close(ctx)
	if fi, err := os.Lstat(filepath.Join(root, "dirlink")); err != nil || fi.Mode()&fs.ModeSymlink == 0 {
		t.Fatalf("dirlink not a symlink: %v %v", fi, err)
	}
}

func TestSetReparsePointRejectsUnsafeTargets(t *testing.T) {
	b, root := writableLinkBackend(t)
	ctx := context.Background()
	for _, point := range []ReparsePoint{
		{Target: `..\outside`, Relative: true},
		{Target: `C:\x`, Relative: false},
		{Target: `\??\C:\x`, Relative: false},
		{Target: `a\..\..\x`, Relative: true},
	} {
		h, err := b.Open(ctx, OpenOptions{Path: "bad", Disposition: DispositionCreate, OpenReparsePoint: true, DesiredAccess: linkWriteAccess})
		if err != nil {
			t.Fatal(err)
		}
		if err := h.(ReparsePointSetter).SetReparsePoint(ctx, point); err == nil {
			t.Fatalf("target %q accepted", point.Target)
		}
		h.Close(ctx)
		os.Remove(filepath.Join(root, "bad"))
	}
}

func TestSetReparsePointRefusesNonEmptyFile(t *testing.T) {
	b, root := writableLinkBackend(t)
	ctx := context.Background()
	writeFile(t, filepath.Join(root, "data"), "x")
	h, err := b.Open(ctx, OpenOptions{Path: "data", Disposition: DispositionOpen, DesiredAccess: linkWriteAccess})
	if err != nil {
		t.Fatal(err)
	}
	defer h.Close(ctx)
	if err := h.(ReparsePointSetter).SetReparsePoint(ctx, ReparsePoint{Target: "y", Relative: true}); err == nil {
		t.Fatal("non-empty file was replaced")
	}
}

func TestLinkHandleDeleteAndRename(t *testing.T) {
	b, root := writableLinkBackend(t)
	ctx := context.Background()
	writeFile(t, filepath.Join(root, "real.txt"), "hello")
	makeSymlink(t, "real.txt", filepath.Join(root, "l1"))
	makeSymlink(t, "real.txt", filepath.Join(root, "l2"))

	h, err := b.Open(ctx, OpenOptions{Path: "l1", Disposition: DispositionOpen, OpenReparsePoint: true, DesiredAccess: accessDelete})
	if err != nil {
		t.Fatal(err)
	}
	if err := h.(Renamer).Rename(ctx, "moved", false); err != nil {
		t.Fatal(err)
	}
	if err := h.(Renamer).Rename(ctx, "l2", false); err == nil {
		t.Fatal("rename without replace overwrote an existing link")
	}
	if err := h.(DeleteDispositionHandle).SetDeletePending(ctx, true); err != nil {
		t.Fatal(err)
	}
	if err := h.Close(ctx); err != nil {
		t.Fatal(err)
	}
	if _, err := os.Lstat(filepath.Join(root, "moved")); !errors.Is(err, fs.ErrNotExist) {
		t.Fatalf("link not deleted: %v", err)
	}
	if _, err := os.Stat(filepath.Join(root, "real.txt")); err != nil {
		t.Fatalf("target removed: %v", err)
	}
}

func TestLinkHandleDeleteDeniedOnReadOnlyNamespace(t *testing.T) {
	b, root := writableLinkBackend(t)
	b.AllowNamespaceWrites = false
	writeFile(t, filepath.Join(root, "real.txt"), "hello")
	makeSymlink(t, "real.txt", filepath.Join(root, "l1"))
	if _, err := b.Open(context.Background(), OpenOptions{Path: "l1", Disposition: DispositionOpen, OpenReparsePoint: true, DesiredAccess: accessDelete}); err == nil {
		t.Fatal("delete access granted without namespace writes")
	}
}
