package server

import (
	"context"
	"encoding/binary"
	"io/fs"
	"iter"
	"testing"

	"github.com/sonroyaalmerol/go-smb-server/smb/vfs"
	"github.com/sonroyaalmerol/go-smb-server/smb/wire"
)

func TestRS4AQueryDirectoryUTF16BufferSize(t *testing.T) {
	for _, name := range []string{"\u4e2d", "\U0001f600"} {
		t.Run(name, func(t *testing.T) {
			ctx := context.Background()
			b := newMemBackend()
			if _, err := b.Open(ctx, vfs.OpenOptions{Path: name, Disposition: vfs.DispositionCreate}); err != nil {
				t.Fatal(err)
			}
			dir, err := b.Open(ctx, vfs.OpenOptions{Path: "/", Disposition: vfs.DispositionOpen})
			if err != nil {
				t.Fatal(err)
			}
			var fid [16]byte
			fid[0] = 9
			tr := &tree{opens: map[[16]byte]*openHandle{fid: {h: dir}}}
			msg := make([]byte, 97)
			binary.LittleEndian.PutUint16(msg[64:66], 33)
			msg[66] = wire.FileNamesInformation
			copy(msg[72:88], fid[:])
			binary.LittleEndian.PutUint32(msg[92:96], 16)
			c := &conn{out: make([]byte, 64)}
			if status := c.handleQueryDirectory(ctx, msg, tr); status != wire.StatusSuccess {
				t.Fatalf("status = %x", status)
			}
			if len(c.out) != 88 || wire.UTF16FromBytes(c.out[84:84+len(wire.UTF16ToBytes(name))]) != name {
				t.Fatalf("invalid response: %x", c.out)
			}
		})
	}
}

func TestRS4AQueryDirectoryPaging(t *testing.T) {
	ctx := context.Background()
	b := newMemBackend()
	for _, name := range []string{"a", "b", "c"} {
		if _, err := b.Open(ctx, vfs.OpenOptions{Path: name, Disposition: vfs.DispositionCreate}); err != nil {
			t.Fatal(err)
		}
	}
	dir, err := b.Open(ctx, vfs.OpenOptions{Path: "/", Disposition: vfs.DispositionOpen})
	if err != nil {
		t.Fatal(err)
	}
	var fid [16]byte
	fid[0] = 9
	tr := &tree{opens: map[[16]byte]*openHandle{fid: {h: dir}}}
	query := func(size uint32, flags uint8, pattern string) (uint32, []byte) {
		name := wire.UTF16ToBytes(pattern)
		msg := make([]byte, 97+len(name))
		binary.LittleEndian.PutUint16(msg[64:66], 33)
		msg[66], msg[67] = wire.FileNamesInformation, flags
		copy(msg[72:88], fid[:])
		binary.LittleEndian.PutUint16(msg[88:90], 97)
		binary.LittleEndian.PutUint16(msg[90:92], uint16(len(name)))
		binary.LittleEndian.PutUint32(msg[92:96], size)
		copy(msg[97:], name)
		c := &conn{out: make([]byte, 64)}
		return c.handleQueryDirectory(ctx, msg, tr), c.out
	}
	check := func(status uint32, out []byte, want string) {
		t.Helper()
		if status != wire.StatusSuccess || len(out) < 84 {
			t.Fatalf("want %q: status=%08x len=%d", want, status, len(out))
		}
		n := int(binary.LittleEndian.Uint32(out[80:84]))
		if len(out) < 84+n || wire.UTF16FromBytes(out[84:84+n]) != want {
			t.Fatalf("want %q: response=%x", want, out)
		}
	}
	for _, want := range []string{"a", "b", "c"} {
		status, out := query(16, 0, "")
		check(status, out, want)
	}
	if status, _ := query(16, 0, ""); status != wire.StatusNoMoreFiles {
		t.Fatalf("end status=%08x", status)
	}
	status, out := query(64, wire.QueryDirRestartScans|wire.QueryDirReturnSingle, "b*")
	check(status, out, "b")
	if binary.LittleEndian.Uint32(out[72:76]) != 0 {
		t.Fatal("single-entry response contained another entry")
	}
	status, out = query(64, wire.QueryDirRestartScans, "")
	check(status, out, "b")
	if status, _ := query(64, 0, ""); status != wire.StatusNoMoreFiles {
		t.Fatalf("pattern continuation status=%08x", status)
	}
	status, out = query(64, wire.QueryDirReopen|wire.QueryDirReturnSingle, "*")
	check(status, out, "a")
	status, out = query(64, wire.QueryDirReturnSingle, "")
	check(status, out, "b")
}

func TestRS4AQueryDirectoryShortBufferRetry(t *testing.T) {
	ctx := context.Background()
	b := newMemBackend()
	if _, err := b.Open(ctx, vfs.OpenOptions{Path: "abcdef", Disposition: vfs.DispositionCreate}); err != nil {
		t.Fatal(err)
	}
	dir, err := b.Open(ctx, vfs.OpenOptions{Path: "/", Disposition: vfs.DispositionOpen})
	if err != nil {
		t.Fatal(err)
	}
	var fid [16]byte
	fid[0] = 9
	tr := &tree{opens: map[[16]byte]*openHandle{fid: {h: dir}}}
	msg := make([]byte, 97)
	binary.LittleEndian.PutUint16(msg[64:66], 33)
	msg[66] = wire.FileNamesInformation
	copy(msg[72:88], fid[:])
	query := func(size uint32) (uint32, []byte) {
		binary.LittleEndian.PutUint32(msg[92:96], size)
		c := &conn{out: make([]byte, 64)}
		return c.handleQueryDirectory(ctx, msg, tr), c.out
	}
	if status, _ := query(11); status != wire.StatusInfoLengthMismatch {
		t.Fatalf("fixed header status=%08x", status)
	}
	status, out := query(14)
	if status != wire.StatusBufferOverflow || len(out) != 86 ||
		binary.LittleEndian.Uint32(out[80:84]) != 12 || wire.UTF16FromBytes(out[84:86]) != "a" {
		t.Fatalf("partial entry status=%08x response=%x", status, out)
	}
	status, out = query(24)
	if status != wire.StatusSuccess || len(out) != 96 || wire.UTF16FromBytes(out[84:96]) != "abcdef" {
		t.Fatalf("retry status=%08x response=%x", status, out)
	}
}

type failingDirectoryHandle struct{ vfs.Handle }

func (h failingDirectoryHandle) Enumerate(context.Context, string) iter.Seq2[vfs.FileInfo, error] {
	return func(yield func(vfs.FileInfo, error) bool) {
		if yield(vfs.FileInfo{Name: "a"}, nil) {
			yield(vfs.FileInfo{}, fs.ErrPermission)
		}
	}
}

func TestRS4AQueryDirectoryEnumerationError(t *testing.T) {
	var fid [16]byte
	fid[0] = 9
	tr := &tree{opens: map[[16]byte]*openHandle{fid: {h: failingDirectoryHandle{}}}}
	msg := make([]byte, 97)
	binary.LittleEndian.PutUint16(msg[64:66], 33)
	msg[66] = wire.FileNamesInformation
	copy(msg[72:88], fid[:])
	binary.LittleEndian.PutUint32(msg[92:96], 64)
	c := &conn{out: make([]byte, 64)}
	if status := c.handleQueryDirectory(context.Background(), msg, tr); status != wire.StatusAccessDenied {
		t.Fatalf("enumeration error status=%08x", status)
	}
}
