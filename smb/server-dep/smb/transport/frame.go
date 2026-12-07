package transport

import (
	"errors"
	"fmt"
	"io"
	"net"
)

const (
	HeaderLen     = 4
	MaxMessageLen = 16 << 20
)

var ErrFrameTooLarge = errors.New("transport: frame exceeds maximum length")

func readUint24(b []byte) uint32 {
	return uint32(b[0])<<16 | uint32(b[1])<<8 | uint32(b[2])
}

func writeUint24(b []byte, v uint32) {
	b[0] = byte(v >> 16)
	b[1] = byte(v >> 8)
	b[2] = byte(v)
}

type FramedConn struct {
	r           io.Reader
	w           io.Writer
	rawConn     net.Conn
	readBuf     []byte
	readHeader  [HeaderLen]byte
	headerRead  int
	payloadRead int
}

func NewFramedConn(c net.Conn) *FramedConn {
	fc := &FramedConn{r: c, w: c, rawConn: c}
	readBuf := make([]byte, 0, 64<<10)
	fc.readBuf = readBuf[:0]
	return fc
}

func (f *FramedConn) ReadMessage() ([]byte, error) {
	if f.headerRead < HeaderLen {
		n, err := io.ReadFull(f.r, f.readHeader[f.headerRead:])
		f.headerRead += n
		if err != nil {
			return nil, fmt.Errorf("transport: read frame header: %w", err)
		}
	}
	if f.readHeader[0] != 0x00 {
		return nil, fmt.Errorf("transport: unexpected frame type byte 0x%02x", f.readHeader[0])
	}
	n := int(readUint24(f.readHeader[1:]))
	if n == 0 {
		f.readBuf = f.readBuf[:0]
		f.headerRead = 0
		return f.readBuf, nil
	}
	if n > MaxMessageLen {
		return nil, fmt.Errorf("%w: %d bytes", ErrFrameTooLarge, n)
	}
	if cap(f.readBuf) < n {
		f.readBuf = make([]byte, n)
	} else {
		f.readBuf = f.readBuf[:n]
	}
	read, err := io.ReadFull(f.r, f.readBuf[f.payloadRead:])
	f.payloadRead += read
	if err != nil {
		return nil, fmt.Errorf("transport: read frame body: %w", err)
	}
	f.headerRead = 0
	f.payloadRead = 0
	return f.readBuf, nil
}

func (f *FramedConn) WriteMessage(payload []byte) error {
	if len(payload) == 0 {
		return errors.New("transport: cannot write empty frame")
	}
	if uint32(len(payload)) > MaxMessageLen {
		return fmt.Errorf("%w: %d bytes", ErrFrameTooLarge, len(payload))
	}
	var header [HeaderLen]byte
	writeUint24(header[1:], uint32(len(payload)))

	n, err := f.w.Write(header[:])
	if err != nil {
		return fmt.Errorf("transport: write frame header: %w", err)
	}
	if n != len(header) {
		return fmt.Errorf("transport: write frame header: %w", io.ErrShortWrite)
	}
	n, err = f.w.Write(payload)
	if err != nil {
		return fmt.Errorf("transport: write frame body: %w", err)
	}
	if n != len(payload) {
		return fmt.Errorf("transport: write frame body: %w", io.ErrShortWrite)
	}
	return nil
}

func (f *FramedConn) Underlying() net.Conn { return f.rawConn }
