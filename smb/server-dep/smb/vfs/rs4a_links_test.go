package vfs

import (
	"context"
	"errors"
	"io"
	"io/fs"
	"os"
	"path/filepath"
	"testing"
)

func makeSymlink(t *testing.T, target, path string) {
	t.Helper()
	if err := os.Symlink(target, path); err != nil {
		t.Skipf("symbolic links unavailable: %v", err)
	}
}

func writeFile(t *testing.T, path, content string) {
	t.Helper()
	if err := os.MkdirAll(filepath.Dir(path), 0o755); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(path, []byte(content), 0o644); err != nil {
		t.Fatal(err)
	}
}

func linkFixture(t *testing.T) string {
	t.Helper()
	root := t.TempDir()
	writeFile(t, filepath.Join(root, "real.txt"), "hello")
	writeFile(t, filepath.Join(root, "sub", "inner.txt"), "inner")
	makeSymlink(t, "real.txt", filepath.Join(root, "link-file-rel"))
	makeSymlink(t, "sub", filepath.Join(root, "link-dir-rel"))
	makeSymlink(t, "link-dir-rel", filepath.Join(root, "link-chain"))
	makeSymlink(t, "link-file-rel", filepath.Join(root, "link-file-chain"))
	makeSymlink(t, "../real.txt", filepath.Join(root, "sub", "link-up"))
	makeSymlink(t, "inner.txt", filepath.Join(root, "sub", "link-inner"))
	makeSymlink(t, "missing-target", filepath.Join(root, "link-broken"))
	makeSymlink(t, "link-loop-b", filepath.Join(root, "link-loop-a"))
	makeSymlink(t, "link-loop-a", filepath.Join(root, "link-loop-b"))
	makeSymlink(t, "../../../etc/passwd", filepath.Join(root, "link-escape"))
	makeSymlink(t, filepath.Join(root, "sub"), filepath.Join(root, "link-dir-abs"))
	makeSymlink(t, t.TempDir(), filepath.Join(root, "link-outside-abs"))
	return root
}

func TestLinkResolverClassifiesTargets(t *testing.T) {
	root := linkFixture(t)
	backend, err := NewReadOnlyBackend(root)
	if err != nil {
		t.Fatal(err)
	}
	defer backend.Close()
	resolve := backend.links.resolve

	for name, want := range map[string]string{
		"real.txt":        "real.txt",
		"link-file-rel":   "real.txt",
		"link-file-chain": "real.txt",
		"link-dir-rel":    "sub",
		"link-chain":      "sub",
		"link-dir-abs":    "sub",
		"sub/link-up":     "real.txt",
		"link-chain/.":    "sub",
	} {
		got, err := resolve(name)
		if err != nil {
			t.Fatalf("resolve %q: %v", name, err)
		}
		if got != want {
			t.Fatalf("resolve %q = %q, want %q", name, got, want)
		}
	}

	for name, want := range map[string]error{
		"link-loop-a":      ErrLinkLoop,
		"link-loop-b":      ErrLinkLoop,
		"link-escape":      ErrLinkEscape,
		"link-outside-abs": ErrLinkEscape,
		"sub/../../x":      ErrLinkEscape,
	} {
		if _, err := resolve(name); !errors.Is(err, want) {
			t.Fatalf("resolve %q: %v, want %v", name, err, want)
		}
	}

	if _, err := resolve("link-broken"); err != nil {
		t.Fatalf("resolve dangling link: %v", err)
	}
	if _, err := resolve("new-file.txt"); err != nil {
		t.Fatalf("resolve missing leaf: %v", err)
	}
}

func TestLinkResolverAcceptsAbsoluteTargetInsideLinkedExport(t *testing.T) {
	real := t.TempDir()
	writeFile(t, filepath.Join(real, "file.txt"), "hello")
	makeSymlink(t, filepath.Join(real, "file.txt"), filepath.Join(real, "abs-file"))
	export := filepath.Join(t.TempDir(), "export")
	makeSymlink(t, real, export)

	backend, err := NewReadOnlyBackend(export)
	if err != nil {
		t.Fatal(err)
	}
	defer backend.Close()
	if got, err := backend.links.resolve("abs-file"); err != nil || got != "file.txt" {
		t.Fatalf("resolve absolute target inside and export reached through a link: %q, %v", got, err)
	}
	if got := readAll(t, backend, "abs-file"); got != "hello" {
		t.Fatalf("read = %q", got)
	}
}

func TestReadOnlyEnumerateReportsLinkTargets(t *testing.T) {
	root := linkFixture(t)
	backend, err := NewReadOnlyBackend(root)
	if err != nil {
		t.Fatal(err)
	}
	defer backend.Close()
	entries := enumerateAll(t, backend, ".")

	if entry, ok := entries["link-dir-rel"]; !ok || !entry.IsDir {
		t.Fatalf("directory link: %+v, present %v", entry, ok)
	}
	if entry, ok := entries["link-dir-abs"]; !ok || !entry.IsDir {
		t.Fatalf("absolute directory link: %+v, present %v", entry, ok)
	}
	if entry, ok := entries["link-file-chain"]; !ok || entry.IsDir || entry.Size != 5 {
		t.Fatalf("file link: %+v, present %v", entry, ok)
	}
	for _, name := range []string{"link-broken", "link-loop-a", "link-loop-b", "link-escape", "link-outside-abs"} {
		if entry, ok := entries[name]; !ok || !entry.IsReparsePoint {
			t.Fatalf("unresolvable link %q should be exposed as a reparse point: %+v, present %v", name, entry, ok)
		}
	}

	nested := enumerateAll(t, backend, "link-chain")
	if entry, ok := nested["link-inner"]; !ok || entry.IsDir || entry.Size != 5 {
		t.Fatalf("nested link: %+v, present %v", entry, ok)
	}
}

func TestReadOnlyOpenFollowsLinks(t *testing.T) {
	root := linkFixture(t)
	backend, err := NewReadOnlyBackend(root)
	if err != nil {
		t.Fatal(err)
	}
	defer backend.Close()

	for name, want := range map[string]string{
		"link-file-rel":          "hello",
		"link-file-chain":        "hello",
		"link-chain/inner.txt":   "inner",
		"link-dir-abs/inner.txt": "inner",
		"sub/link-up":            "hello",
	} {
		if got := readAll(t, backend, name); got != want {
			t.Fatalf("read %q = %q, want %q", name, got, want)
		}
	}

	for name, want := range map[string]error{
		"link-broken":      fs.ErrNotExist,
		"link-loop-a":      ErrLinkLoop,
		"link-escape":      ErrLinkEscape,
		"link-outside-abs": ErrLinkEscape,
	} {
		if _, err := backend.Open(context.Background(), OpenOptions{Path: name, Disposition: DispositionOpen}); !errors.Is(err, want) {
			t.Fatalf("open %q: %v, want %v", name, err, want)
		}
	}
}

func TestOpenReparsePointReturnsLinkObject(t *testing.T) {
	root := linkFixture(t)
	backend, err := NewReadOnlyBackend(root)
	if err != nil {
		t.Fatal(err)
	}
	defer backend.Close()

	h, err := backend.Open(context.Background(), OpenOptions{
		Path: "link-dir-abs", Disposition: DispositionOpen, OpenReparsePoint: true,
	})
	if err != nil {
		t.Fatal(err)
	}
	defer h.Close(context.Background())
	info, err := h.Stat(context.Background())
	if err != nil {
		t.Fatal(err)
	}
	if !info.IsReparsePoint || !info.IsDir {
		t.Fatalf("reparse point info: %+v", info)
	}
	point, ok := h.(ReparsePointHandle)
	if !ok {
		t.Fatal("reparse-point open does not expose reparse data")
	}
	target, ok := point.GetReparsePoint()
	if !ok || !target.Relative || target.Target != "sub" {
		t.Fatalf("absolute in-share link was not mapped to its share-relative target: %+v, %v", target, ok)
	}

	broken, err := backend.Open(context.Background(), OpenOptions{
		Path: "link-broken", Disposition: DispositionOpen, OpenReparsePoint: true,
	})
	if err != nil {
		t.Fatalf("open dangling link itself: %v", err)
	}
	defer broken.Close(context.Background())
	brokenPoint, ok := broken.(ReparsePointHandle)
	if !ok {
		t.Fatal("dangling link handle does not expose reparse data")
	}
	target, ok = brokenPoint.GetReparsePoint()
	if !ok || target.Target != "missing-target" || !target.Relative {
		t.Fatalf("dangling target: %+v, %v", target, ok)
	}
}

func TestConfinedOpenResolvesLinksBeforeWriting(t *testing.T) {
	root := linkFixture(t)
	backend, err := NewConfinedBackend(root)
	if err != nil {
		t.Fatal(err)
	}
	defer backend.Close()
	ctx := context.Background()

	h, err := backend.Open(ctx, OpenOptions{Path: "link-dir-rel/created.txt", Disposition: DispositionCreate, DesiredAccess: accessGenericRead | accessGenericWrite})
	if err != nil {
		t.Fatal(err)
	}
	if _, err := h.Write(ctx, 0, []byte("data")); err != nil {
		t.Fatal(err)
	}
	if err := h.Close(ctx); err != nil {
		t.Fatal(err)
	}
	data, err := os.ReadFile(filepath.Join(root, "sub", "created.txt"))
	if err != nil || string(data) != "data" {
		t.Fatalf("created through link: %q, %v", data, err)
	}

	if _, err := backend.Open(ctx, OpenOptions{Path: "link-escape", Disposition: DispositionOverwrite, DesiredAccess: accessGenericWrite}); !errors.Is(err, ErrLinkEscape) {
		t.Fatalf("overwrite through escaping link: %v", err)
	}
	if _, err := backend.Open(ctx, OpenOptions{Path: "link-loop-a", Disposition: DispositionOpen, DesiredAccess: accessGenericRead}); !errors.Is(err, ErrLinkLoop) {
		t.Fatalf("open through loop: %v", err)
	}
}

func enumerateAll(t *testing.T, backend *ReadOnlyBackend, name string) map[string]FileInfo {
	t.Helper()
	ctx := context.Background()
	h, err := backend.Open(ctx, OpenOptions{Path: name, Disposition: DispositionOpen})
	if err != nil {
		t.Fatalf("open %q: %v", name, err)
	}
	defer h.Close(ctx)
	entries := make(map[string]FileInfo)
	for fi, err := range h.Enumerate(ctx, "*") {
		if err != nil {
			t.Fatalf("enumerate %q: %v", name, err)
		}
		entries[fi.Name] = fi
	}
	return entries
}

func readAll(t *testing.T, backend *ReadOnlyBackend, name string) string {
	t.Helper()
	ctx := context.Background()
	h, err := backend.Open(ctx, OpenOptions{Path: name, Disposition: DispositionOpen})
	if err != nil {
		t.Fatalf("open %q: %v", name, err)
	}
	defer h.Close(ctx)
	var data []byte
	buf := make([]byte, 4096)
	for offset := int64(0); ; {
		n, err := h.Read(ctx, offset, buf)
		data = append(data, buf[:n]...)
		offset += int64(n)
		if errors.Is(err, io.EOF) || n == 0 {
			return string(data)
		}
		if err != nil {
			t.Fatalf("read %q: %v", name, err)
		}
	}
}
