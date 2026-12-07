package server

import (
	"context"
	"encoding/binary"
	"os"
	"path/filepath"
	"testing"

	"github.com/sonroyaalmerol/go-smb-server/smb/vfs"
	"github.com/sonroyaalmerol/go-smb-server/smb/wire"
)

func TestRS4ADeleteDispositionForDirectory(t *testing.T) {
	ctx := context.Background()
	b := newMemBackend()
	dir, err := b.Open(ctx, vfs.OpenOptions{Path: "/", Disposition: vfs.DispositionOpen})
	if err != nil {
		t.Fatal(err)
	}

	var fid [16]byte
	fid[0] = 9
	oh := &openHandle{h: dir, desiredAccess: 0x00010000}
	tr := &tree{share: vfs.NewDiskShare("share", b), opens: map[[16]byte]*openHandle{fid: oh}}
	msg := make([]byte, 97)
	binary.LittleEndian.PutUint16(msg[64:66], 33)
	msg[66], msg[67] = wire.InfoFile, wire.FileDispositionInformation
	binary.LittleEndian.PutUint32(msg[68:72], 1)
	binary.LittleEndian.PutUint16(msg[72:74], 96)
	copy(msg[80:96], fid[:])
	msg[96] = 1
	if _, err := b.Open(ctx, vfs.OpenOptions{Path: "child", Disposition: vfs.DispositionCreate}); err != nil {
		t.Fatal(err)
	}
	c := &conn{out: make([]byte, 64)}
	if status := c.handleSetInfo(ctx, msg, tr); status != wire.StatusDirectoryNotEmpty || oh.deletePending {
		t.Fatalf("nonempty directory: status=%x pending=%v", status, oh.deletePending)
	}
	if err := b.Remove(ctx, "child"); err != nil {
		t.Fatal(err)
	}
	c = &conn{out: make([]byte, 64)}
	if status := c.handleSetInfo(ctx, msg, tr); status != wire.StatusSuccess || !oh.deletePending {
		t.Fatalf("empty directory: status=%x pending=%v", status, oh.deletePending)
	}
	oh.deletePending = false
	oh.desiredAccess = 1
	c = &conn{out: make([]byte, 64)}
	if status := c.handleSetInfo(ctx, msg, tr); status != wire.StatusAccessDenied || oh.deletePending {
		t.Fatalf("without delete access: status=%x pending=%v", status, oh.deletePending)
	}
}

func TestConfinedBackendRejectsDeleteOnClose(t *testing.T) {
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
	c := &conn{}
	msg := buildCreate(1, 1, "fixture", wire.FileOpen)
	binary.LittleEndian.PutUint32(msg[wire.HeaderSize+40:], wire.FileDeleteOnClose)
	var fileID [16]byte
	if status := c.handleCreate(context.Background(), msg, &wire.Header{}, tr, &fileID); status != wire.StatusNotSupported {
		t.Fatalf("delete-on-close returned %x", status)
	}
	data, err := os.ReadFile(path)
	if err != nil || string(data) != "unchanged" {
		t.Fatalf("fixture changed: %q, %v", data, err)
	}
}
