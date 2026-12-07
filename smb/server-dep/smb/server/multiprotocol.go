package server

import (
	"bytes"
	"encoding/binary"

	"github.com/sonroyaalmerol/go-smb-server/smb/wire"
)

// Accept the legacy negotiate envelope used to discover SMB2. All subsequent
// requests must use SMB2. SMB1 sessions and file operations are unsupported.
func (c *conn) multiProtocolNegotiate(msg []byte) []byte {
	const legacyNegotiate = 0x72
	const wildcard = 0x02ff
	if c.negotiated || c.legacyNegotiated || len(msg) < 35 ||
		msg[4] != legacyNegotiate || msg[32] != 0 ||
		int(binary.LittleEndian.Uint16(msg[33:35])) != len(msg)-35 {
		return nil
	}
	dialect := uint16(0)
	for offered := msg[35:]; len(offered) != 0; {
		if offered[0] != 2 {
			return nil
		}
		end := bytes.IndexByte(offered[1:], 0)
		if end < 0 {
			return nil
		}
		switch string(offered[1 : 1+end]) {
		case "SMB 2.???":
			dialect = wildcard
		case "SMB 2.002":
			if dialect == 0 && !c.srv.requireEnc {
				dialect = wire.DialectSMB202
			}
		}
		offered = offered[2+end:]
	}
	if dialect == 0 {
		return nil
	}
	c.legacyNegotiated = true
	if dialect != wildcard {
		c.negotiated = true
		c.dialect = dialect
	}
	c.creditBalance = 1
	header := wire.NewHeader(wire.CmdNegotiate)
	header.Flags = wire.FlagServerToRedir
	header.Credit = 1
	response := wire.NegotiateResponse{
		SecurityMode: wire.SigningEnabled, DialectRevision: dialect, ServerGuid: c.srv.guid,
		MaxTransactSize: c.srv.maxTransact, MaxReadSize: c.srv.maxRead, MaxWriteSize: c.srv.maxWrite,
	}
	return response.Append(header.Append(nil))
}
