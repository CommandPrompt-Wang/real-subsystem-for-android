package wire

import (
	"encoding/binary"
	"testing"
)

func TestRS4AQueryInfoWithoutInputBuffer(t *testing.T) {
	msg := make([]byte, HeaderSize+40)
	body := msg[HeaderSize:]
	binary.LittleEndian.PutUint16(body, 41)
	binary.LittleEndian.PutUint32(body[16:], 0x1234)
	binary.LittleEndian.PutUint32(body[20:], 0x5678)
	body[24] = 0x9a
	var req QueryInfoRequest
	if err := req.Parse(msg); err != nil {
		t.Fatal(err)
	}
	if req.AdditionalInfo != 0x1234 || req.Flags != 0x5678 || req.FileId[0] != 0x9a {
		t.Fatalf("incorrect query fields: %#v", req)
	}
}
