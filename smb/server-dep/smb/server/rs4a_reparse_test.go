package server

import (
	"context"
	"encoding/binary"
	"os"
	"path/filepath"
	"testing"
	"unicode/utf16"

	"github.com/sonroyaalmerol/go-smb-server/smb/vfs"
	"github.com/sonroyaalmerol/go-smb-server/smb/wire"
)

func TestParseSymlinkReparseBufferRoundTrip(t *testing.T) {
	want := vfs.ReparsePoint{Target: `..\数据\a.txt`, Relative: true}
	data, err := buildSymlinkReparseBuffer(want)
	if err != nil {
		t.Fatal(err)
	}
	got, err := parseSymlinkReparseBuffer(data)
	if err != nil || got != want {
		t.Fatalf("got %+v, %v; want %+v", got, err, want)
	}
	if _, err := parseSymlinkReparseBuffer(data[:len(data)-2]); err == nil {
		t.Fatal("truncated buffer accepted")
	}
}

func TestBuildSymlinkReparseBuffer(t *testing.T) {
	data, err := buildSymlinkReparseBuffer(vfs.ReparsePoint{Target: `..\storage\self\primary`, Relative: true})
	if err != nil {
		t.Fatal(err)
	}
	if got := binary.LittleEndian.Uint32(data[:4]); got != 0xA000000C {
		t.Fatalf("reparse tag = %08x", got)
	}
	if got, want := int(binary.LittleEndian.Uint16(data[4:6])), len(data)-8; got != want {
		t.Fatalf("reparse data length = %d, want %d", got, want)
	}
	if got := binary.LittleEndian.Uint32(data[16:20]); got != 1 {
		t.Fatalf("relative flag = %d, want 1", got)
	}
	substituteLength := int(binary.LittleEndian.Uint16(data[10:12]))
	printOffset := int(binary.LittleEndian.Uint16(data[12:14]))
	printLength := int(binary.LittleEndian.Uint16(data[14:16]))
	if printOffset != substituteLength+2 || substituteLength != printLength {
		t.Fatalf("invalid path offsets: substitute=%d print offset=%d print=%d", substituteLength, printOffset, printLength)
	}
	decode := func(start, length int) string {
		units := make([]uint16, length/2)
		for i := range units {
			units[i] = binary.LittleEndian.Uint16(data[start+i*2:])
		}
		return string(utf16.Decode(units))
	}
	if got := decode(20, substituteLength); got != `..\storage\self\primary` {
		t.Fatalf("substitute name = %q", got)
	}
	if got := decode(20+printOffset, printLength); got != `..\storage\self\primary` {
		t.Fatalf("print name = %q", got)
	}
}

func TestHandleIoctlGetReparsePoint(t *testing.T) {
	root := t.TempDir()
	if err := createSymlinkForTest(root); err != nil {
		t.Fatal(err)
	}
	backend, err := vfs.NewReadOnlyBackend(root)
	if err != nil {
		t.Fatal(err)
	}
	defer backend.Close()
	handle, err := backend.Open(context.Background(), vfs.OpenOptions{
		Path: "link", Disposition: vfs.DispositionOpen, OpenReparsePoint: true,
	})
	if err != nil {
		t.Fatal(err)
	}
	defer handle.Close(context.Background())

	var fileID [16]byte
	fileID[0] = 9
	tree := &tree{opens: map[[16]byte]*openHandle{fileID: {h: handle}}}
	msg := make([]byte, wire.HeaderSize+56)
	binary.LittleEndian.PutUint16(msg[wire.HeaderSize:wire.HeaderSize+2], 57)
	binary.LittleEndian.PutUint32(msg[wire.HeaderSize+4:wire.HeaderSize+8], wire.FSCTLGetReparsePoint)
	copy(msg[wire.HeaderSize+8:wire.HeaderSize+24], fileID[:])
	binary.LittleEndian.PutUint32(msg[wire.HeaderSize+44:wire.HeaderSize+48], 1024)

	c := &conn{out: make([]byte, wire.HeaderSize)}
	status := c.handleIoctl(context.Background(), msg, tree)
	if status != wire.StatusSuccess {
		t.Fatalf("GET_REPARSE_POINT status = %08x", status)
	}
	outputLength := int(binary.LittleEndian.Uint32(c.out[wire.HeaderSize+36 : wire.HeaderSize+40]))
	outputOffset := int(binary.LittleEndian.Uint32(c.out[wire.HeaderSize+32 : wire.HeaderSize+36]))
	if outputLength == 0 || outputOffset != wire.HeaderSize+48 || outputOffset+outputLength != len(c.out) {
		t.Fatalf("invalid IOCTL output range: offset=%d length=%d response=%d", outputOffset, outputLength, len(c.out))
	}
	if got := binary.LittleEndian.Uint32(c.out[outputOffset : outputOffset+4]); got != 0xA000000C {
		t.Fatalf("response reparse tag = %08x", got)
	}

	binary.LittleEndian.PutUint32(msg[wire.HeaderSize+44:wire.HeaderSize+48], 1)
	c = &conn{out: make([]byte, wire.HeaderSize)}
	if status := c.handleIoctl(context.Background(), msg, tree); status != wire.StatusBufferTooSmall {
		t.Fatalf("short output status = %08x, want %08x", status, wire.StatusBufferTooSmall)
	}
}

func TestToFileAttributesMarksReparsePoints(t *testing.T) {
	if got := toFileAttributes(vfs.FileInfo{IsDir: true, IsReparsePoint: true}); got != 0x410 {
		t.Fatalf("directory reparse attributes = %08x", got)
	}
	if got := toFileAttributes(vfs.FileInfo{IsReparsePoint: true}); got != 0x420 {
		t.Fatalf("file reparse attributes = %08x", got)
	}
}

func TestQueryDirectoryReturnsSymlinkTag(t *testing.T) {
	root := t.TempDir()
	if err := os.WriteFile(filepath.Join(root, "target"), []byte("data"), 0600); err != nil {
		t.Fatal(err)
	}
	if err := createSymlinkForTest(root); err != nil {
		t.Fatal(err)
	}
	backend, err := vfs.NewReadOnlyBackend(root)
	if err != nil {
		t.Fatal(err)
	}
	defer backend.Close()

	for _, tc := range []struct {
		name       string
		class      byte
		nameOffset int
	}{
		{"full", wire.FileFullDirectoryInformation, 68},
		{"both", wire.FileBothDirectoryInformation, 94},
		{"id-both", wire.FileIdBothDirectoryInformation, 104},
	} {
		t.Run(tc.name, func(t *testing.T) {
			dir, err := backend.Open(context.Background(), vfs.OpenOptions{Path: ".", Disposition: vfs.DispositionOpen})
			if err != nil {
				t.Fatal(err)
			}
			defer dir.Close(context.Background())
			var fid [16]byte
			fid[0] = 9
			tr := &tree{opens: map[[16]byte]*openHandle{fid: {h: dir}}}
			msg := make([]byte, 97)
			binary.LittleEndian.PutUint16(msg[64:66], 33)
			msg[66] = tc.class
			copy(msg[72:88], fid[:])
			binary.LittleEndian.PutUint32(msg[92:96], 4096)
			c := &conn{out: make([]byte, 64)}
			if status := c.handleQueryDirectory(context.Background(), msg, tr); status != wire.StatusSuccess {
				t.Fatalf("query directory status = %08x", status)
			}
			seen := map[string]bool{}
			for offset := 72; ; {
				entry := c.out[offset:]
				nameLength := int(binary.LittleEndian.Uint32(entry[60:64]))
				name := wire.UTF16FromBytes(entry[tc.nameOffset : tc.nameOffset+nameLength])
				seen[name] = true
				tag := binary.LittleEndian.Uint32(entry[64:68])
				if name == "link" && tag != wire.IOReparseTagSymlink {
					t.Errorf("link reparse tag = %08x", tag)
				}
				if name == "target" && tag != 0 {
					t.Errorf("ordinary file EA size = %08x", tag)
				}
				next := int(binary.LittleEndian.Uint32(entry[:4]))
				if next == 0 {
					break
				}
				offset += next
			}
			if !seen["link"] || !seen["target"] {
				t.Fatalf("missing entries: %v", seen)
			}
		})
	}
}

func createSymlinkForTest(root string) error {
	return os.Symlink("target", filepath.Join(root, "link"))
}
