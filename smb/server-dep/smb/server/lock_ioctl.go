package server

import (
	"context"
	"encoding/binary"
	"errors"
	"sync"
	"unicode/utf16"

	"github.com/sonroyaalmerol/go-smb-server/smb/vfs"
	"github.com/sonroyaalmerol/go-smb-server/smb/wire"
)

func buildSymlinkReparseBuffer(point vfs.ReparsePoint) ([]byte, error) {
	target := utf16.Encode([]rune(point.Target))
	pathBytes := make([]byte, 0, (len(target)+2)*4)
	for _, unit := range target {
		pathBytes = binary.LittleEndian.AppendUint16(pathBytes, unit)
	}
	pathBytes = binary.LittleEndian.AppendUint16(pathBytes, 0)
	substituteLength := len(target) * 2
	printOffset := len(pathBytes)
	for _, unit := range target {
		pathBytes = binary.LittleEndian.AppendUint16(pathBytes, unit)
	}
	pathBytes = binary.LittleEndian.AppendUint16(pathBytes, 0)

	const symlinkHeaderSize = 12
	dataLength := symlinkHeaderSize + len(pathBytes)
	if substituteLength > 0xffff || printOffset > 0xffff || dataLength > 0xffff {
		return nil, errors.New("symbolic link reparse data exceeds the SMB limit")
	}
	out := make([]byte, 8+dataLength)
	binary.LittleEndian.PutUint32(out[0:4], wire.IOReparseTagSymlink)
	binary.LittleEndian.PutUint16(out[4:6], uint16(dataLength))
	binary.LittleEndian.PutUint16(out[8:10], 0)
	binary.LittleEndian.PutUint16(out[10:12], uint16(substituteLength))
	binary.LittleEndian.PutUint16(out[12:14], uint16(printOffset))
	binary.LittleEndian.PutUint16(out[14:16], uint16(substituteLength))
	if point.Relative {
		binary.LittleEndian.PutUint32(out[16:20], 1)
	}
	copy(out[20:], pathBytes)
	return out, nil
}

// parseSymlinkReparseBuffer decodes a SYMLINK_REPARSE_DATA_BUFFER sent by a client.
func parseSymlinkReparseBuffer(b []byte) (vfs.ReparsePoint, error) {
	if len(b) < 20 || binary.LittleEndian.Uint32(b[0:4]) != wire.IOReparseTagSymlink {
		return vfs.ReparsePoint{}, errors.New("not a symbolic link reparse buffer")
	}
	if int(binary.LittleEndian.Uint16(b[4:6]))+8 != len(b) {
		return vfs.ReparsePoint{}, errors.New("bad reparse data length")
	}
	offset := int(binary.LittleEndian.Uint16(b[8:10]))
	length := int(binary.LittleEndian.Uint16(b[10:12]))
	start := 20 + offset
	if length%2 != 0 || start+length > len(b) {
		return vfs.ReparsePoint{}, errors.New("bad substitute name")
	}
	units := make([]uint16, length/2)
	for i := range units {
		units[i] = binary.LittleEndian.Uint16(b[start+2*i:])
	}
	return vfs.ReparsePoint{
		Target:   string(utf16.Decode(units)),
		Relative: binary.LittleEndian.Uint32(b[16:20])&1 != 0,
	}, nil
}

type lockRange struct {
	start, end uint64
	exclusive  bool
}

type lockManager struct {
	mu     sync.Mutex
	ranges []lockRange
}

type lockMgrSet struct {
	mu   sync.Mutex
	mgrs map[string]*lockManager
}

func newLockMgrSet() *lockMgrSet {
	return &lockMgrSet{mgrs: make(map[string]*lockManager)}
}

func (s *lockMgrSet) manager(path string) *lockManager {
	s.mu.Lock()
	defer s.mu.Unlock()
	m, ok := s.mgrs[path]
	if !ok {
		m = &lockManager{}
		s.mgrs[path] = m
	}
	return m
}

func (m *lockManager) conflicts(start, end uint64, exclusive bool) (int, bool) {
	for i, r := range m.ranges {
		overlap := start < r.end && r.start < end
		if overlap && (r.exclusive || exclusive) {
			return i, true
		}
	}
	return -1, false
}

func (m *lockManager) tryLock(start, length uint64, exclusive, failImmediately bool) bool {
	end := start + length
	m.mu.Lock()
	defer m.mu.Unlock()
	if _, conflict := m.conflicts(start, end, exclusive); conflict {
		if failImmediately {
			return false
		}
		return false
	}
	m.ranges = append(m.ranges, lockRange{start: start, end: end, exclusive: exclusive})
	return true
}

func (m *lockManager) unlock(start, length uint64) {
	end := start + length
	m.mu.Lock()
	defer m.mu.Unlock()
	for i, r := range m.ranges {
		if r.start == start && r.end == end {
			m.ranges = append(m.ranges[:i], m.ranges[i+1:]...)
			return
		}
	}
}

func (c *conn) handleLock(_ context.Context, msg []byte, tr *tree) uint32 {
	var req wire.LockRequest
	if err := req.Parse(msg); err != nil {
		return c.errBody(wire.StatusInvalidParameter)
	}
	oh, ok := tr.opens[req.FileId]
	if !ok {
		return c.errBody(wire.StatusInvalidHandle)
	}
	lm := tr.locks.manager(oh.path)
	for _, l := range req.Locks {
		switch {
		case l.Flags&wire.LockFlagUnlock != 0:
			lm.unlock(l.Offset, l.Length)
		case l.Flags&wire.LockFlagExclusiveLock != 0:
			if !lm.tryLock(l.Offset, l.Length, true, l.Flags&wire.LockFlagFailImmediately != 0) {
				return c.errBody(wire.StatusLockConflict)
			}
		case l.Flags&wire.LockFlagSharedLock != 0:
			if !lm.tryLock(l.Offset, l.Length, false, l.Flags&wire.LockFlagFailImmediately != 0) {
				return c.errBody(wire.StatusLockConflict)
			}
		default:
			return c.errBody(wire.StatusInvalidParameter)
		}
	}
	c.out = wire.LockResponseAppend(c.out)
	return wire.StatusSuccess
}

func (c *conn) handleIoctl(ctx context.Context, msg []byte, tr *tree) uint32 {
	var req wire.IoctlRequest
	if err := req.Parse(msg); err != nil {
		c.log.Debug("invalid IOCTL request", "err", err, "length", len(msg))
		return c.errBody(wire.StatusInvalidParameter)
	}
	switch req.CtlCode {
	case wire.FSCTLValidateNegotiateInfo:
		if c.requiresEncryption() && !c.validateNegotiateInfo(req.Input) {
			c.invalid = true
			return c.errBody(wire.StatusAccessDenied)
		}
		dialect := c.srv.dialect
		if c.negotiated {
			dialect = c.dialect
		}
		resp := buildValidateNegotiateInfo(dialect, c.srv.guid, c.negotiateCapabilities())
		c.out = wire.IoctlResponseAppend(c.out, req.CtlCode, req.FileId, nil, resp, req.Flags)
		return wire.StatusSuccess
	case wire.FSCTLQueryNetworkInterfaceInfo:
		c.out = wire.IoctlResponseAppend(c.out, req.CtlCode, req.FileId, nil, nil, req.Flags)
		return wire.StatusSuccess
	case wire.FSCTLGetReparsePoint:
		if tr == nil {
			return c.errBody(wire.StatusInvalidDeviceRequest)
		}
		oh, ok := tr.opens[req.FileId]
		if !ok {
			return c.errBody(wire.StatusInvalidHandle)
		}
		handle, ok := oh.h.(vfs.ReparsePointHandle)
		if !ok {
			return c.errBody(wire.StatusNotAReparsePoint)
		}
		point, ok := handle.GetReparsePoint()
		if !ok {
			return c.errBody(wire.StatusNotAReparsePoint)
		}
		resp, err := buildSymlinkReparseBuffer(point)
		if err != nil {
			c.log.Warn("failed to encode symbolic link reparse point", "err", err)
			return c.errBody(wire.StatusInvalidParameter)
		}
		if req.MaxOutputResponse < uint32(len(resp)) {
			return c.errBody(wire.StatusBufferTooSmall)
		}
		c.out = wire.IoctlResponseAppend(c.out, req.CtlCode, req.FileId, nil, resp, req.Flags)
		return wire.StatusSuccess
	case wire.FSCTLSetReparsePoint:
		if tr == nil {
			return c.errBody(wire.StatusInvalidDeviceRequest)
		}
		oh, ok := tr.opens[req.FileId]
		if !ok {
			return c.errBody(wire.StatusInvalidHandle)
		}
		setter, ok := oh.h.(vfs.ReparsePointSetter)
		if !ok {
			return c.errBody(wire.StatusAccessDenied)
		}
		point, err := parseSymlinkReparseBuffer(req.Input)
		if err != nil {
			return c.errBody(wire.StatusIoReparseTagMismatch)
		}
		if err := setter.SetReparsePoint(ctx, point); err != nil {
			return c.errBody(osErrToStatus(err))
		}
		c.out = wire.IoctlResponseAppend(c.out, req.CtlCode, req.FileId, nil, nil, req.Flags)
		return wire.StatusSuccess
	case wire.FSCTLPipeWait:
		c.out = wire.IoctlResponseAppend(c.out, req.CtlCode, req.FileId, nil, nil, req.Flags)
		return wire.StatusSuccess
	case wire.FSCTLPipeTransceive:
		if tr != nil {
			if oh, ok := tr.opens[req.FileId]; ok {
				if pp, ok2 := oh.h.(vfs.PipeProcessor); ok2 {
					result := pp.ProcessPipe(ctx, req.Input)
					c.out = wire.IoctlResponseAppend(c.out, req.CtlCode, req.FileId, nil, result, req.Flags)
					return wire.StatusSuccess
				}
			}
		}
		return c.errBody(wire.StatusNotSupported)
	default:
		if tr == nil {
			return c.errBody(wire.StatusInvalidDeviceRequest)
		}
		if _, ok := tr.opens[req.FileId]; !ok {
			return c.errBody(wire.StatusInvalidHandle)
		}
		return c.errBody(wire.StatusNotSupported)
	}
}

func (c *conn) validateNegotiateInfo(input []byte) bool {
	if !c.negotiated || len(input) < 24 {
		return false
	}
	count := int(binary.LittleEndian.Uint16(input[22:24]))
	if count == 0 || len(input) != 24+2*count {
		return false
	}
	var guid [16]byte
	copy(guid[:], input[4:20])
	if binary.LittleEndian.Uint32(input[:4]) != c.clientCaps || guid != c.clientGUID ||
		binary.LittleEndian.Uint16(input[20:22]) != c.clientMode {
		return false
	}
	dialects := make([]uint16, count)
	for i := range dialects {
		dialects[i] = binary.LittleEndian.Uint16(input[24+i*2:])
	}
	maxDialect := c.srv.dialect
	if maxDialect > wire.DialectSMB302 {
		maxDialect = wire.DialectSMB302
	}
	return pickDialect(dialects, maxDialect) == c.dialect
}

func buildValidateNegotiateInfo(dialect uint16, guid [16]byte, capabilities uint32) []byte {
	out := make([]byte, 24)
	binary.LittleEndian.PutUint32(out[:4], capabilities)
	copy(out[4:20], guid[:])
	out[20] = byte(wire.SigningEnabled)
	out[21] = 0
	out[22] = byte(dialect)
	out[23] = byte(dialect >> 8)
	return out
}
