package server

import (
	"context"
	"encoding/binary"
	"net"
	"testing"
	"time"

	"github.com/sonroyaalmerol/go-smb-server/smb/transport"
	"github.com/sonroyaalmerol/go-smb-server/smb/vfs"
	"github.com/sonroyaalmerol/go-smb-server/smb/wire"
)

func TestSingleConnectionRejectsAdditionalClients(t *testing.T) {
	srv, err := New(WithAddr("127.0.0.1:0"), WithShares(vfs.NewDiskShare("share", newMemBackend())), WithLogger(discardLogger()), WithSingleConnection())
	if err != nil {
		t.Fatal(err)
	}
	ctx, cancel := context.WithCancel(context.Background())
	done := make(chan error, 1)
	go func() { done <- srv.ListenAndServe(ctx) }()
	defer func() {
		cancel()
		if err := <-done; err != nil {
			t.Errorf("server shutdown: %v", err)
		}
	}()
	var addr string
	deadline := time.Now().Add(5 * time.Second)
	for time.Now().Before(deadline) {
		srv.mu.Lock()
		if srv.listener != nil {
			addr = srv.listener.Addr().String()
		}
		srv.mu.Unlock()
		if addr != "" {
			break
		}
		time.Sleep(time.Millisecond)
	}
	if addr == "" {
		t.Fatal("listener did not start")
	}
	first, err := net.Dial("tcp", addr)
	if err != nil {
		t.Fatal(err)
	}
	defer first.Close()
	fc := transport.NewFramedConn(first)
	hdr := wire.NewHeader(wire.CmdNegotiate)
	hdr.Credit = 1
	body := make([]byte, 38)
	binary.LittleEndian.PutUint16(body[:2], 36)
	binary.LittleEndian.PutUint16(body[2:4], 1)
	binary.LittleEndian.PutUint16(body[36:], wire.DialectSMB302)
	mustWrite(t, fc, append(hdr.Append(nil), body...))
	if reply, _ := readReply(t, fc); reply.Status != wire.StatusSuccess {
		t.Fatalf("first negotiation: %x", reply.Status)
	}
	second, err := net.Dial("tcp", addr)
	if err != nil {
		t.Fatal(err)
	}
	defer second.Close()
	if err := second.SetReadDeadline(time.Now().Add(3 * time.Second)); err != nil {
		t.Fatal(err)
	}
	var b [1]byte
	if _, err := second.Read(b[:]); err == nil {
		t.Fatal("second client was not rejected")
	} else if nerr, ok := err.(net.Error); ok && nerr.Timeout() {
		t.Fatal("second client timed out instead of being rejected")
	}
}
