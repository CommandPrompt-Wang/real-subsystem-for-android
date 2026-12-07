package server

import (
	"context"
	"encoding/binary"
	"errors"
	"os"
	"path/filepath"
	"testing"

	"github.com/sonroyaalmerol/go-smb-server/smb/vfs"
	"github.com/sonroyaalmerol/go-smb-server/smb/wire"
)

func TestConnectionCleanupReleasesShareAccess(t *testing.T) {
	ctx := context.Background()
	root := t.TempDir()
	if err := os.WriteFile(filepath.Join(root, "file"), []byte("safe"), 0o600); err != nil {
		t.Fatal(err)
	}
	b, err := vfs.NewConfinedBackend(root)
	if err != nil {
		t.Fatal(err)
	}
	defer b.Close()
	opts := vfs.OpenOptions{Path: "file", Disposition: vfs.DispositionOpen, DesiredAccess: 0x40000000}
	h, err := b.Open(ctx, opts)
	if err != nil {
		t.Fatal(err)
	}
	if _, err := b.Open(ctx, opts); !errors.Is(err, vfs.ErrSharingViolation) {
		t.Fatalf("expected share conflict before cleanup: %v", err)
	}
	c := &conn{
		connDone: make(chan struct{}),
		sessions: map[uint64]*session{1: {trees: map[uint32]*tree{
			1: {opens: map[[16]byte]*openHandle{{1}: {h: h}}},
		}}},
	}
	c.cleanup()
	h, err = b.Open(ctx, opts)
	if err != nil {
		t.Fatalf("open after disconnect cleanup: %v", err)
	}
	if err := h.Close(ctx); err != nil {
		t.Fatal(err)
	}
}

func TestCreateShareConflictDoesNotTruncate(t *testing.T) {
	ctx := context.Background()
	root := t.TempDir()
	path := filepath.Join(root, "fixture")
	if err := os.WriteFile(path, []byte("unchanged"), 0o600); err != nil {
		t.Fatal(err)
	}
	b, err := vfs.NewConfinedBackend(root)
	if err != nil {
		t.Fatal(err)
	}
	defer b.Close()
	tr := &tree{share: vfs.NewDiskShare("share", b), opens: make(map[[16]byte]*openHandle)}
	srv := &Server{}
	WithoutOplocks()(srv)
	c := &conn{srv: srv}
	var fileID [16]byte
	reader := buildCreate(1, 1, "fixture", wire.FileOpen)
	const batchOplock = 0x09
	reader[wire.HeaderSize+3] = batchOplock
	binary.LittleEndian.PutUint32(reader[wire.HeaderSize+24:], 0x80000000)
	binary.LittleEndian.PutUint32(reader[wire.HeaderSize+32:], 1)
	if status := c.handleCreate(ctx, reader, &wire.Header{}, tr, &fileID); status != wire.StatusSuccess {
		t.Fatalf("reader returned %x", status)
	}
	defer c.closeAllOpens(ctx, tr)
	if got := c.out[2]; got != 0 {
		t.Fatalf("CREATE granted oplock level %#x with oplocks disabled", got)
	}
	writer := buildCreate(1, 1, "fixture", wire.FileOverwrite)
	binary.LittleEndian.PutUint32(writer[wire.HeaderSize+24:], 0x40000000)
	binary.LittleEndian.PutUint32(writer[wire.HeaderSize+32:], 3)
	if status := c.handleCreate(ctx, writer, &wire.Header{}, tr, &fileID); status != wire.StatusSharingViolation {
		t.Fatalf("conflicting overwrite returned %x", status)
	}
	data, err := os.ReadFile(path)
	if err != nil || string(data) != "unchanged" {
		t.Fatalf("conflicting overwrite changed fixture: %q, %v", data, err)
	}
}
