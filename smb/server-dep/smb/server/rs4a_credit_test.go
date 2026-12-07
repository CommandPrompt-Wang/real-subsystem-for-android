package server

import (
	"encoding/binary"
	"testing"

	"github.com/sonroyaalmerol/go-smb-server/smb/transport"
	"github.com/sonroyaalmerol/go-smb-server/smb/wire"
)

func TestZeroChargeRequestsReplenishCredits(t *testing.T) {
	client, srvConn := newPipeConns()
	defer client.Close()
	srv := newTestServer(newMemBackend())
	srv.maxCredits = 8
	cancel := serveOn(srv, srvConn)
	defer cancel()
	fc := transport.NewFramedConn(client)

	body := make([]byte, 38)
	binary.LittleEndian.PutUint16(body[0:2], 36)
	binary.LittleEndian.PutUint16(body[2:4], 1)
	binary.LittleEndian.PutUint16(body[36:38], wire.DialectSMB302)
	hdr := wire.NewHeader(wire.CmdNegotiate)
	hdr.Credit = 0
	mustWrite(t, fc, append(hdr.Append(nil), body...))
	reply, _ := readReply(t, fc)
	if reply.Credit != 1 {
		t.Fatalf("negotiate granted %d credits, want 1", reply.Credit)
	}

	for i := 0; i < 3; i++ {
		hdr = wire.NewHeader(wire.CmdEcho)
		hdr.MessageId = uint64(i + 1)
		hdr.Credit = 1
		hdr.CreditCharge = 0
		mustWrite(t, fc, append(hdr.Append(nil), []byte{4, 0, 0, 0}...))
		reply, _ = readReply(t, fc)
		if reply.Credit != 1 {
			t.Fatalf("request %d granted %d credits, want 1", i, reply.Credit)
		}
	}
}
