package server

import (
	"context"
	"encoding/binary"
	"syscall"
	"testing"

	"github.com/sonroyaalmerol/go-smb-server/smb/vfs"
	"github.com/sonroyaalmerol/go-smb-server/smb/wire"
)

type allocationHandle struct {
	vfs.Handle
	info  vfs.FileInfo
	size  int64
	calls int
	err   error
}

func (h *allocationHandle) Stat(context.Context) (vfs.FileInfo, error) {
	return h.info, nil
}

func (h *allocationHandle) SetAllocationSize(_ context.Context, size int64) error {
	h.size, h.calls = size, h.calls+1
	return h.err
}

func TestRS4ASetAllocationInformation(t *testing.T) {
	cases := []struct {
		name   string
		length int
		value  uint64
		access uint32
		dir    bool
		err    error
		want   uint32
		calls  int
	}{
		{"reserve", 8, 4096, 2, false, nil, wire.StatusSuccess, 1},
		{"short", 7, 0, 2, false, nil, wire.StatusInfoLengthMismatch, 0},
		{"negative", 8, ^uint64(0), 2, false, nil, wire.StatusInvalidParameter, 0},
		{"read only", 8, 4096, 1, false, nil, wire.StatusAccessDenied, 0},
		{"directory", 8, 4096, 2, true, nil, wire.StatusInvalidParameter, 0},
		{"disk full", 8, 4096, 2, false, syscall.ENOSPC, wire.StatusDiskFull, 1},
	}
	for _, tc := range cases {
		t.Run(tc.name, func(t *testing.T) {
			h := &allocationHandle{info: vfs.FileInfo{IsDir: tc.dir}, err: tc.err}
			var fid [16]byte
			fid[0] = 9
			tr := &tree{opens: map[[16]byte]*openHandle{fid: {h: h, desiredAccess: tc.access}}}
			msg := make([]byte, 104)
			binary.LittleEndian.PutUint16(msg[64:66], 33)
			msg[66], msg[67] = wire.InfoFile, wire.FileAllocationInformation
			binary.LittleEndian.PutUint32(msg[68:72], uint32(tc.length))
			binary.LittleEndian.PutUint16(msg[72:74], 96)
			copy(msg[80:96], fid[:])
			binary.LittleEndian.PutUint64(msg[96:104], tc.value)
			c := &conn{out: make([]byte, 64)}
			got := c.handleSetInfo(context.Background(), msg, tr)
			if got != tc.want || h.calls != tc.calls || (h.calls != 0 && h.size != int64(tc.value)) {
				t.Fatalf("status=%x calls=%d size=%d", got, h.calls, h.size)
			}

		})
	}
}

func TestRS4AQueryAllocationAndEOF(t *testing.T) {
	allocation := uint64(4096)
	h := &allocationHandle{info: vfs.FileInfo{Size: 37, AllocationSize: &allocation}}
	var fid [16]byte
	fid[0] = 9
	tr := &tree{opens: map[[16]byte]*openHandle{fid: {h: h}}}
	for _, tc := range []struct {
		class            uint8
		allocationOffset int
		eofOffset        int
	}{
		{wire.FileStandardInfoClass, 72, 80},
		{wire.FileNetworkOpenInformation, 104, 112},
	} {
		msg := make([]byte, 104)
		binary.LittleEndian.PutUint16(msg[64:66], 41)
		msg[66], msg[67] = wire.InfoFile, tc.class
		binary.LittleEndian.PutUint32(msg[68:72], 128)
		copy(msg[88:104], fid[:])
		c := &conn{out: make([]byte, 64)}
		if got := c.handleQueryInfo(context.Background(), msg, tr); got != wire.StatusSuccess {
			t.Fatalf("class %x status = %x", tc.class, got)
		}
		if a, e := binary.LittleEndian.Uint64(c.out[tc.allocationOffset:]), binary.LittleEndian.Uint64(c.out[tc.eofOffset:]); a != 4096 || e != 37 {
			t.Fatalf("class %x allocation=%d EOF=%d", tc.class, a, e)
		}
	}
}
