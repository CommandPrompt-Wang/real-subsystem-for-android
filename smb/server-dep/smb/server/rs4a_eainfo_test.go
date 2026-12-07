package server

import (
	"context"
	"encoding/binary"
	"testing"

	"github.com/sonroyaalmerol/go-smb-server/smb/vfs"
	"github.com/sonroyaalmerol/go-smb-server/smb/wire"
)

func TestRS4AQueryFileEaInformation(t *testing.T) {
	handle, err := newMemBackend().Open(context.Background(), vfs.OpenOptions{Path: "a.txt", Disposition: vfs.DispositionCreate})
	if err != nil {
		t.Fatal(err)
	}
	var fid [16]byte
	fid[0] = 9
	tr := &tree{opens: map[[16]byte]*openHandle{fid: {h: handle}}}
	for _, size := range []uint32{3, 4} {
		msg := make([]byte, 104)
		binary.LittleEndian.PutUint16(msg[64:66], 41)
		msg[66], msg[67] = wire.InfoFile, wire.FileEaInfoClass
		binary.LittleEndian.PutUint32(msg[68:72], size)
		copy(msg[88:104], fid[:])
		c := &conn{out: make([]byte, 64)}
		status := c.handleQueryInfo(context.Background(), msg, tr)
		if size == 3 {
			if status != wire.StatusInfoLengthMismatch {
				t.Fatalf("short buffer status = %x", status)
			}
			continue
		}
		if status != wire.StatusSuccess || len(c.out) != 76 ||
			binary.LittleEndian.Uint32(c.out[68:72]) != 4 ||
			binary.LittleEndian.Uint32(c.out[72:76]) != 0 {
			t.Fatalf("invalid EA info: status=%x response=%x", status, c.out)
		}
	}
}
