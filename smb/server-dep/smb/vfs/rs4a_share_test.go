package vfs

import (
	"context"
	"errors"
	"os"
	"path/filepath"
	"testing"
)

func TestConfinedShareAccessPreventsTruncation(t *testing.T) {
	ctx := context.Background()
	root := t.TempDir()
	target := filepath.Join(root, "file")
	if err := os.WriteFile(target, []byte("original"), 0o600); err != nil {
		t.Fatal(err)
	}
	b, err := NewConfinedBackend(root)
	if err != nil {
		t.Fatal(err)
	}
	defer b.Close()
	reader, err := b.Open(ctx, OpenOptions{Path: "file", Disposition: DispositionOpen, DesiredAccess: accessGenericRead, ShareAccess: shareRead})
	if err != nil {
		t.Fatal(err)
	}
	opts := OpenOptions{Path: "file", Disposition: DispositionOverwrite, DesiredAccess: accessGenericWrite, ShareAccess: shareRead | shareWrite}
	if _, err := b.Open(ctx, opts); !errors.Is(err, ErrSharingViolation) {
		t.Fatalf("conflicting overwrite: %v", err)
	}
	data, err := os.ReadFile(target)
	if err != nil || string(data) != "original" {
		t.Fatalf("conflicting overwrite changed file: %q, %v", data, err)
	}
	if err := reader.Close(ctx); err != nil {
		t.Fatal(err)
	}
	writer, err := b.Open(ctx, OpenOptions{Path: "file", Disposition: DispositionOpen, DesiredAccess: accessGenericWrite, ShareAccess: shareRead | shareWrite})
	if err != nil {
		t.Fatal(err)
	}
	if _, err := b.Open(ctx, OpenOptions{Path: "file", Disposition: DispositionOpen, DesiredAccess: accessGenericRead, ShareAccess: shareRead}); !errors.Is(err, ErrSharingViolation) {
		t.Fatalf("reverse share conflict: %v", err)
	}
	if err := os.Symlink("file", filepath.Join(root, "alias")); err == nil {
		if _, err := b.Open(ctx, OpenOptions{Path: "alias", Disposition: DispositionOpen, DesiredAccess: accessGenericRead, ShareAccess: shareRead}); !errors.Is(err, ErrSharingViolation) {
			t.Fatalf("alias bypassed share conflict: %v", err)
		}
	}
	if err := writer.Close(ctx); err != nil {
		t.Fatal(err)
	}
	h, err := b.Open(ctx, opts)
	if err != nil {
		t.Fatalf("opening after close: %v", err)
	}
	if err := h.Close(ctx); err != nil {
		t.Fatal(err)
	}
}

func TestConfinedConcurrentExclusiveOpens(t *testing.T) {
	ctx := context.Background()
	root := t.TempDir()
	if err := os.WriteFile(filepath.Join(root, "file"), []byte("safe"), 0o600); err != nil {
		t.Fatal(err)
	}
	b, err := NewConfinedBackend(root)
	if err != nil {
		t.Fatal(err)
	}
	defer b.Close()
	type result struct {
		handle Handle
		err    error
	}
	start := make(chan struct{})
	results := make(chan result, 2)
	for range 2 {
		go func() {
			<-start
			h, err := b.Open(ctx, OpenOptions{Path: "file", Disposition: DispositionOpen, DesiredAccess: accessGenericWrite})
			results <- result{h, err}
		}()
	}
	close(start)
	first, second := <-results, <-results
	successes, conflicts := 0, 0
	for _, result := range []result{first, second} {
		switch {
		case result.err == nil:
			successes++
			defer result.handle.Close(ctx)
		case errors.Is(result.err, ErrSharingViolation):
			conflicts++
		default:
			t.Fatalf("unexpected open error: %v", result.err)
		}
	}
	if successes != 1 || conflicts != 1 {
		t.Fatalf("got %d successful opens and %d conflicts", successes, conflicts)
	}
}
