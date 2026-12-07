package server

import (
	"encoding/binary"
	"testing"

	"github.com/sonroyaalmerol/go-smb-server/smb/vfs"
	"github.com/sonroyaalmerol/go-smb-server/smb/wire"
)

func TestRS4AFilesystemSizeInformation(t *testing.T) {
	c := &conn{}
	space := vfs.FilesystemSpace{TotalBlocks: 100, AvailableBlocks: 30, FreeBlocks: 40, BlockSize: 4096}
	size := c.filesystemInfo(wire.FileFsSizeInformation, space, false)
	if len(size) != 24 || binary.LittleEndian.Uint64(size[0:8]) != 100 ||
		binary.LittleEndian.Uint64(size[8:16]) != 30 ||
		binary.LittleEndian.Uint32(size[16:20]) != 1 ||
		binary.LittleEndian.Uint32(size[20:24]) != 4096 {
		t.Fatal("invalid FileFsSizeInformation")
	}
	full := c.filesystemInfo(wire.FileFsFullSizeInformation, space, false)
	if len(full) != 32 || binary.LittleEndian.Uint64(full[0:8]) != 100 ||
		binary.LittleEndian.Uint64(full[8:16]) != 30 ||
		binary.LittleEndian.Uint64(full[16:24]) != 40 ||
		binary.LittleEndian.Uint32(full[24:28]) != 1 ||
		binary.LittleEndian.Uint32(full[28:32]) != 4096 {
		t.Fatal("invalid FileFsFullSizeInformation")
	}
}

func TestRS4AFilesystemVolumeInformation(t *testing.T) {
	c := &conn{}
	info := c.filesystemInfo(wire.FileFsVolumeInformation, vfs.FilesystemSpace{}, false)
	n := binary.LittleEndian.Uint32(info[12:16])
	if len(info) != 18+int(n) || wire.UTF16FromBytes(info[18:]) != "SMBShare" {
		t.Fatal("invalid FileFsVolumeInformation")
	}
}

func TestRS4AFilesystemQueryBufferLength(t *testing.T) {
	tests := []struct {
		max    uint32
		status uint32
		length uint32
	}{
		{17, wire.StatusInfoLengthMismatch, 0},
		{18, wire.StatusBufferOverflow, 18},
		{24, wire.StatusBufferOverflow, 24},
		{34, wire.StatusSuccess, 34},
	}
	for _, tt := range tests {
		c := &conn{out: make([]byte, wire.HeaderSize)}
		info := c.filesystemInfo(wire.FileFsVolumeInformation, vfs.FilesystemSpace{}, false)
		if got := c.filesystemQueryResponse(info, 18, tt.max); got != tt.status {
			t.Fatalf("max=%d status=%x want=%x", tt.max, got, tt.status)
		}
		if tt.status != wire.StatusInfoLengthMismatch {
			if got := binary.LittleEndian.Uint32(c.out[68:72]); got != tt.length {
				t.Fatalf("max=%d length=%d want=%d", tt.max, got, tt.length)
			}
		}
	}
}

func TestRS4AFilesystemReadOnlyAttribute(t *testing.T) {
	c := &conn{}
	const fileReadOnlyVolume = 0x00080000
	for _, readOnly := range []bool{false, true} {
		info := c.filesystemInfo(wire.FileFsAttributeInformation, vfs.FilesystemSpace{}, readOnly)
		got := binary.LittleEndian.Uint32(info[:4])&fileReadOnlyVolume != 0
		if got != readOnly {
			t.Fatalf("read-only volume flag = %t, want %t", got, readOnly)
		}
	}
}
