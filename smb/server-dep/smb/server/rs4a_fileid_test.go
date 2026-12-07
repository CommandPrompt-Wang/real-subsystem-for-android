package server

import (
	"context"
	"encoding/binary"
	"testing"

	"github.com/sonroyaalmerol/go-smb-server/smb/vfs"
	"github.com/sonroyaalmerol/go-smb-server/smb/wire"
)

type rs4aIDHandle struct {
	vfs.Handle
}

func (h rs4aIDHandle) Stat(ctx context.Context) (vfs.FileInfo, error) {
	fi, err := h.Handle.Stat(ctx)
	fi.FileID = 0x123456789abcdef0
	return fi, err
}

func TestRS4AQueryFileInternalInformation(t *testing.T) {
	backend := newMemBackend()
	handle, err := backend.Open(context.Background(), vfs.OpenOptions{Path: "a.txt", Disposition: vfs.DispositionCreate})
	if err != nil {
		t.Fatal(err)
	}
	var fid [16]byte
	fid[0] = 9
	tr := &tree{opens: map[[16]byte]*openHandle{fid: {h: rs4aIDHandle{handle}}}}
	for _, size := range []uint32{7, 8} {
		msg := make([]byte, 104)
		binary.LittleEndian.PutUint16(msg[64:66], 41)
		msg[66], msg[67] = wire.InfoFile, wire.FileInternalInfoClass
		binary.LittleEndian.PutUint32(msg[68:72], size)
		copy(msg[88:104], fid[:])
		c := &conn{out: make([]byte, 64)}
		status := c.handleQueryInfo(context.Background(), msg, tr)
		if size == 7 {
			if status != wire.StatusInfoLengthMismatch {
				t.Fatalf("short buffer status = %x", status)
			}
			continue
		}
		if status != wire.StatusSuccess || len(c.out) != 80 ||
			binary.LittleEndian.Uint32(c.out[68:72]) != 8 ||
			binary.LittleEndian.Uint64(c.out[72:80]) != 0x123456789abcdef0 {
			t.Fatalf("invalid internal info: status=%x response=%x", status, c.out)
		}
	}
}
