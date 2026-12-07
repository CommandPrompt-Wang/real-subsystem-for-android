package server

import (
	"context"
	"encoding/binary"
	"strings"

	"github.com/sonroyaalmerol/go-smb-server/smb/vfs"
	"github.com/sonroyaalmerol/go-smb-server/smb/wire"
)

func (c *conn) handleQueryInfo(ctx context.Context, msg []byte, tr *tree) uint32 {
	var req wire.QueryInfoRequest
	if err := req.Parse(msg); err != nil {
		return c.errBody(wire.StatusInvalidParameter)
	}
	oh, ok := tr.opens[req.FileId]
	if !ok {
		return c.errBody(wire.StatusInvalidHandle)
	}

	switch req.InfoType {
	case wire.InfoFile:
		fi, err := oh.h.Stat(ctx)
		if err != nil {
			return c.errBody(osErrToStatus(err))
		}
		basic := wire.FileBasicInformation{
			CreationTime:   wire.TimeToFiletime(fi.CreationTime),
			LastAccessTime: wire.TimeToFiletime(fi.LastAccess),
			LastWriteTime:  wire.TimeToFiletime(fi.LastWrite),
			ChangeTime:     wire.TimeToFiletime(fi.ChangeTime),
			FileAttributes: toFileAttributes(fi),
		}
		standard := wire.FileStandardInformation{
			AllocationSize: fi.AllocatedSize(),
			EndOfFile:      uint64(fi.Size),
			NumberOfLinks:  1,
			DeletePending:  boolToU8(oh.deletePending),
			Directory:      boolToU8(fi.IsDir),
		}
		var info []byte
		switch req.FileInfoClass {
		case wire.FileBasicInfoClass:
			info = basic.Append(nil)
		case wire.FileStandardInfoClass:
			info = standard.Append(nil)
		case wire.FileInternalInfoClass:
			if req.OutputBufferLength < 8 {
				return c.errBody(wire.StatusInfoLengthMismatch)
			}
			info = make([]byte, 8)
			binary.LittleEndian.PutUint64(info, fi.FileID)
		case wire.FileEaInfoClass:
			if req.OutputBufferLength < 4 {
				return c.errBody(wire.StatusInfoLengthMismatch)
			}
			info = make([]byte, 4)
		case wire.FileAllInformation:
			info = wire.FileAllInformationAppend(nil, basic, standard)
		case wire.FileNetworkOpenInformation:
			info = networkOpenInfo(basic, fi.Size, fi.AllocatedSize())
		default:
			return c.errBody(wire.StatusInvalidParameter)
		}
		if uint32(len(info)) > req.OutputBufferLength {
			info = info[:req.OutputBufferLength]
		}
		c.out = wire.QueryInfoResponseAppend(c.out, info)
		return wire.StatusSuccess

	case wire.InfoFilesystem:
		var space vfs.FilesystemSpace
		if req.FileInfoClass == wire.FileFsSizeInformation || req.FileInfoClass == wire.FileFsFullSizeInformation {
			spacer, ok := tr.share.Backend().(vfs.FilesystemSpacer)
			if !ok {
				return c.errBody(wire.StatusNotSupported)
			}
			var err error
			space, err = spacer.FilesystemSpace(ctx)
			if err != nil {
				c.log.Error("filesystem space query failed", "err", err)
				return c.errBody(osErrToStatus(err))
			}
		}
		info := c.filesystemInfo(req.FileInfoClass, space, isReadOnlyBackend(tr.share.Backend()))
		if info == nil {
			return c.errBody(wire.StatusInvalidParameter)
		}
		fixed := len(info)
		switch req.FileInfoClass {
		case wire.FileFsVolumeInformation:
			fixed = 18
		case wire.FileFsAttributeInformation:
			fixed = 12
		}
		return c.filesystemQueryResponse(info, fixed, req.OutputBufferLength)

	default:
		return c.errBody(wire.StatusNotSupported)
	}
}

func (c *conn) filesystemQueryResponse(info []byte, fixed int, max uint32) uint32 {
	if max < uint32(fixed) {
		return c.errBody(wire.StatusInfoLengthMismatch)
	}
	status := wire.StatusSuccess
	if max < uint32(len(info)) {
		info = info[:max]
		status = wire.StatusBufferOverflow
	}
	c.out = wire.QueryInfoResponseAppend(c.out, info)
	return status
}

func networkOpenInfo(basic wire.FileBasicInformation, size int64, allocation uint64) []byte {
	out := make([]byte, 56)
	putLE64(out[0:8], basic.CreationTime)
	putLE64(out[8:16], basic.LastAccessTime)
	putLE64(out[16:24], basic.LastWriteTime)
	putLE64(out[24:32], basic.ChangeTime)
	putLE64(out[32:40], allocation)
	putLE64(out[40:48], uint64(size))
	out[48], out[49], out[50], out[51] = byte(basic.FileAttributes), byte(basic.FileAttributes>>8), byte(basic.FileAttributes>>16), byte(basic.FileAttributes>>24)
	return out
}

func (c *conn) filesystemInfo(class uint8, space vfs.FilesystemSpace, readOnly bool) []byte {
	switch class {
	case wire.FileFsAttributeInformation:
		name := wire.UTF16ToBytes("SMB")
		out := make([]byte, 12+len(name))
		const fileReadOnlyVolume = 0x00080000
		flags := uint32(0x00020005)
		if readOnly {
			flags |= fileReadOnlyVolume
		}
		binary.LittleEndian.PutUint32(out[:4], flags)
		binary.LittleEndian.PutUint32(out[4:8], 255)
		for i := range 4 {
			out[8+i] = byte(uint32(len(name)) >> (8 * i))
		}
		copy(out[12:], name)
		return out
	case wire.FileFsSizeInformation:
		out := make([]byte, 24)
		put64LE(out[0:8], space.TotalBlocks)
		put64LE(out[8:16], space.AvailableBlocks)
		binary.LittleEndian.PutUint32(out[16:20], 1)
		binary.LittleEndian.PutUint32(out[20:24], space.BlockSize)
		return out
	case wire.FileFsFullSizeInformation:
		out := make([]byte, 32)
		put64LE(out[0:8], space.TotalBlocks)
		put64LE(out[8:16], space.AvailableBlocks)
		put64LE(out[16:24], space.FreeBlocks)
		binary.LittleEndian.PutUint32(out[24:28], 1)
		binary.LittleEndian.PutUint32(out[28:32], space.BlockSize)
		return out
	case wire.FileFsVolumeInformation:
		label := wire.UTF16ToBytes("SMBShare")
		out := make([]byte, 18+len(label))
		out[8] = 0x04
		for i := range 4 {
			out[12+i] = byte(uint32(len(label)) >> (8 * i))
		}
		copy(out[18:], label)
		return out
	default:
		return nil
	}
}

func (c *conn) handleSetInfo(ctx context.Context, msg []byte, tr *tree) uint32 {
	if tr.share != nil {
		if ro, ok := tr.share.Backend().(interface{ ReadOnly() bool }); ok && ro.ReadOnly() {
			return c.errBody(wire.StatusAccessDenied)
		}
	}
	var req wire.SetInfoRequest
	if err := req.Parse(msg); err != nil {
		return c.errBody(wire.StatusInvalidParameter)
	}
	if c.log != nil {
		c.log.Debug("set info", "type", req.InfoType, "class", req.FileInfoClass)
	}
	oh, ok := tr.opens[req.FileId]
	if !ok {
		return c.errBody(wire.StatusInvalidHandle)
	}

	if req.InfoType == wire.InfoFile {
		switch req.FileInfoClass {
		case wire.FileDispositionInformation:
			if len(req.Buffer) < 1 {
				return c.errBody(wire.StatusInvalidParameter)
			}
			if h, ok := oh.h.(vfs.DeleteDispositionHandle); ok {
				if err := h.SetDeletePending(ctx, req.Buffer[0] != 0); err != nil {
					return c.errBody(osErrToStatus(err))
				}
				oh.deletePending = req.Buffer[0] != 0
				break
			}
			if req.Buffer[0] != 0 {
				if _, ok := tr.share.Backend().(vfs.Remover); !ok {
					return c.errBody(wire.StatusNotSupported)
				}
			}
			if oh.desiredAccess&(0x00010000|0x10000000) == 0 {
				return c.errBody(wire.StatusAccessDenied)
			}
			if req.Buffer[0] != 0 {
				fi, err := oh.h.Stat(ctx)
				if err != nil {
					return c.errBody(osErrToStatus(err))
				}
				if fi.IsDir {
					for _, err := range oh.h.Enumerate(ctx, "*") {
						if err != nil {
							return c.errBody(osErrToStatus(err))
						}
						return c.errBody(wire.StatusDirectoryNotEmpty)
					}
				}
			}
			oh.deletePending = req.Buffer[0] != 0

		case wire.FileBasicInfoClass:
			var bi wire.FileBasicInformation
			if err := bi.Parse(req.Buffer); err != nil {
				return c.errBody(wire.StatusInvalidParameter)
			}
			// Negative FILETIME values control automatic updates on the open handle.
			if bi.LastAccessTime >= 1<<63 || bi.LastWriteTime >= 1<<63 {
				return c.errBody(wire.StatusNotSupported)
			}
			if si, ok := oh.h.(vfs.SetInfoer); ok {
				var req vfs.SetInfoRequest
				if bi.CreationTime != 0 {
					t := wire.FiletimeToTime(bi.CreationTime)
					req.CreationTime = &t
				}
				if bi.LastAccessTime != 0 {
					t := wire.FiletimeToTime(bi.LastAccessTime)
					req.LastAccessTime = &t
				}
				if bi.LastWriteTime != 0 {
					t := wire.FiletimeToTime(bi.LastWriteTime)
					req.LastWriteTime = &t
				}
				if bi.ChangeTime != 0 {
					t := wire.FiletimeToTime(bi.ChangeTime)
					req.ChangeTime = &t
				}
				if bi.FileAttributes != 0 {
					req.Attributes = &bi.FileAttributes
				}
				if err := si.SetInfo(ctx, &req); err != nil {
					return c.errBody(osErrToStatus(err))
				}
			} else {
				return c.errBody(wire.StatusNotSupported)
			}

		case wire.FileEndOfFileInformation:
			if len(req.Buffer) < 8 {
				return c.errBody(wire.StatusInvalidParameter)
			}
			newSize := readLE64(req.Buffer[0:8])
			if si, ok := oh.h.(vfs.SetInfoer); ok {
				if err := si.SetInfo(ctx, &vfs.SetInfoRequest{EndOfFile: &newSize}); err != nil {
					return c.errBody(osErrToStatus(err))
				}
			} else {
				return c.errBody(wire.StatusNotSupported)
			}

		case wire.FileAllocationInformation:
			if len(req.Buffer) < 8 {
				return c.errBody(wire.StatusInfoLengthMismatch)
			}
			size := int64(binary.LittleEndian.Uint64(req.Buffer[:8]))
			if size < 0 {
				return c.errBody(wire.StatusInvalidParameter)
			}
			if oh.desiredAccess&(0x00000002|0x40000000|0x10000000) == 0 {
				return c.errBody(wire.StatusAccessDenied)
			}
			fi, err := oh.h.Stat(ctx)
			if err != nil {
				return c.errBody(osErrToStatus(err))
			}
			if fi.IsDir {
				return c.errBody(wire.StatusInvalidParameter)
			}
			sizer, ok := oh.h.(vfs.AllocationSizer)
			if !ok {
				return c.errBody(wire.StatusNotSupported)
			}
			if err := sizer.SetAllocationSize(ctx, size); err != nil {
				return c.errBody(osErrToStatus(err))
			}

		case wire.FileRenameInformation:
			if len(req.Buffer) < 20 {
				return c.errBody(wire.StatusInvalidParameter)
			}
			if oh.desiredAccess&(0x00010000|0x10000000) == 0 {
				return c.errBody(wire.StatusAccessDenied)
			}
			if binary.LittleEndian.Uint64(req.Buffer[8:16]) != 0 {
				return c.errBody(wire.StatusInvalidParameter)
			}
			replaceIfExist := req.Buffer[0] != 0
			fnLen := le32(req.Buffer[16:20])
			if fnLen == 0 || fnLen%2 != 0 || uint64(fnLen) > uint64(len(req.Buffer)-20) {
				return c.errBody(wire.StatusInvalidParameter)
			}
			newName := wire.UTF16FromBytes(req.Buffer[20 : 20+fnLen])
			if rn, ok := oh.h.(vfs.Renamer); ok {
				if err := rn.Rename(ctx, newName, replaceIfExist); err != nil {
					return c.errBody(osErrToStatus(err))
				}
				oh.path = strings.TrimLeft(strings.ReplaceAll(newName, "\\", "/"), "/")
			} else {
				return c.errBody(wire.StatusNotSupported)
			}

		default:
			return c.errBody(wire.StatusNotSupported)
		}
		c.out = wire.SetInfoResponseAppend(c.out)
		return wire.StatusSuccess
	}
	return c.errBody(wire.StatusNotSupported)
}

func (c *conn) handleFlush(ctx context.Context, msg []byte, tr *tree) uint32 {
	if len(msg) < wire.HeaderSize+24 || binary.LittleEndian.Uint16(msg[wire.HeaderSize:]) != 24 {
		return c.errBody(wire.StatusInvalidParameter)
	}
	var id [16]byte
	copy(id[:], msg[wire.HeaderSize+8:wire.HeaderSize+24])
	oh, ok := tr.opens[id]
	if !ok {
		return c.errBody(wire.StatusInvalidHandle)
	}
	flusher, ok := oh.h.(vfs.Flusher)
	if !ok {
		return c.errBody(wire.StatusNotSupported)
	}
	if err := flusher.Flush(ctx); err != nil {
		return c.errBody(osErrToStatus(err))
	}
	c.out = wire.FlushResponseAppend(c.out)
	return wire.StatusSuccess
}

func boolToU8(b bool) uint8 {
	if b {
		return 1
	}
	return 0
}

func put64LE(dst []byte, v uint64) {
	for i := range 8 {
		dst[i] = byte(v >> (8 * i))
	}
}

func putLE64(dst []byte, v uint64) {
	for i := range 8 {
		dst[i] = byte(v >> (8 * i))
	}
}

func readLE64(b []byte) int64 {
	return int64(uint64(b[0]) | uint64(b[1])<<8 | uint64(b[2])<<16 | uint64(b[3])<<24 |
		uint64(b[4])<<32 | uint64(b[5])<<40 | uint64(b[6])<<48 | uint64(b[7])<<56)
}
