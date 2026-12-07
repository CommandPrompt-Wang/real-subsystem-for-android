package server

import (
	"context"
	"encoding/binary"
	"errors"
	"testing"

	"github.com/sonroyaalmerol/go-smb-server/smb/vfs"
	"github.com/sonroyaalmerol/go-smb-server/smb/wire"
)

type testFlushHandle struct {
	vfs.Handle
	err error
}

func (h *testFlushHandle) Flush(context.Context) error { return h.err }

func TestFlushReportsFailure(t *testing.T) {
	var id [16]byte
	id[0] = 1
	h := &testFlushHandle{err: errors.New("flush failure")}
	tr := &tree{opens: map[[16]byte]*openHandle{id: {h: h}}}
	msg := make([]byte, wire.HeaderSize+24)
	binary.LittleEndian.PutUint16(msg[wire.HeaderSize:], 24)
	copy(msg[wire.HeaderSize+8:], id[:])
	c := &conn{}
	if status := c.handleFlush(context.Background(), msg, tr); status == wire.StatusSuccess {
		t.Fatal("flush failure reported as success")
	}

	h.err = nil
	if status := c.handleFlush(context.Background(), msg, tr); status != wire.StatusSuccess {
		t.Fatalf("successful flush returned %x", status)
	}
	msg[wire.HeaderSize+8] = 2
	if status := c.handleFlush(context.Background(), msg, tr); status != wire.StatusInvalidHandle {
		t.Fatalf("unknown handle returned %x", status)
	}
}
