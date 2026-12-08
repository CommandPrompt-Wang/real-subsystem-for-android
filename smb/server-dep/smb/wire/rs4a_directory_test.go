package wire

import (
	"bytes"
	"encoding/binary"
	"testing"
)

func TestRS4AUTF16SupplementaryCharacters(t *testing.T) {
	name := "x\U0001f600.txt"
	want := []byte{0x78, 0, 0x3d, 0xd8, 0x00, 0xde, 0x2e, 0, 0x74, 0, 0x78, 0, 0x74, 0}
	if got := UTF16ToBytes(name); !bytes.Equal(got, want) {
		t.Fatalf("encoded = %x, want %x", got, want)
	}
	if got := UTF16FromBytes(want); got != name {
		t.Fatalf("decoded = %q, want %q", got, name)
	}
}

func TestRS4AFileFullDirectoryInfo(t *testing.T) {
	buf, start := AppendFileFullDirInfo(nil, FileInfo{Name: "item.txt"})
	if start != 0 || binary.LittleEndian.Uint32(buf[60:64]) != 16 ||
		binary.LittleEndian.Uint32(buf[64:68]) != 0 ||
		UTF16FromBytes(buf[68:84]) != "item.txt" || len(buf)%8 != 0 {
		t.Fatal("invalid FileFullDirectoryInformation entry")
	}

}

func TestRS4AFileNamesInfo(t *testing.T) {
	buf, start := AppendFileNamesInfo(nil, FileInfo{Name: "item.txt"})
	if start != 0 || binary.LittleEndian.Uint32(buf[8:12]) != 16 ||
		UTF16FromBytes(buf[12:28]) != "item.txt" || len(buf)%8 != 0 {
		t.Fatal("invalid FileNamesInformation entry")
	}
}

func TestRS4AFileBothDirectoryInfo(t *testing.T) {
	buf, start := AppendFileBothDirInfo(nil, FileInfo{Name: "item.txt", EndOfFile: 15})
	if start != 0 || binary.LittleEndian.Uint32(buf[60:64]) != 16 ||
		binary.LittleEndian.Uint32(buf[64:68]) != 0 || buf[68] != 0 ||
		binary.LittleEndian.Uint64(buf[40:48]) != 15 ||
		UTF16FromBytes(buf[94:110]) != "item.txt" || len(buf)%8 != 0 {
		t.Fatal("invalid FileBothDirectoryInformation entry")
	}
}

func TestRS4AFileIdBothDirectoryInfo(t *testing.T) {
	buf, _ := AppendFileIdBothDirInfo(nil, FileInfo{Name: "item.txt", FileID: 0x123456789abcdef0})
	if binary.LittleEndian.Uint64(buf[96:104]) != 0x123456789abcdef0 ||
		UTF16FromBytes(buf[104:120]) != "item.txt" {
		t.Fatal("invalid FileIdBothDirectoryInformation")
	}
}

func TestRS4ADirectoryInformationReparseTags(t *testing.T) {
	for _, tc := range []struct {
		name   string
		encode func([]byte, FileInfo) ([]byte, int)
	}{
		{"full", AppendFileFullDirInfo},
		{"both", AppendFileBothDirInfo},
		{"id-both", AppendFileIdBothDirInfo},
	} {
		t.Run(tc.name, func(t *testing.T) {
			for _, tag := range []uint32{0, IOReparseTagSymlink} {
				buf, start := tc.encode([]byte{1, 2, 3}, FileInfo{Name: "item", ReparseTag: tag})
				if got := binary.LittleEndian.Uint32(buf[start+64 : start+68]); got != tag {
					t.Fatalf("reparse tag = %08x, want %08x", got, tag)
				}
			}
		})
	}
}
