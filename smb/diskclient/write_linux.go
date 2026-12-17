// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

//go:build linux

package main

import (
	"bytes"
	"context"
	"crypto/sha256"
	"encoding/hex"
	"encoding/json"
	"io"
	"net/url"
	"path"
	"strconv"
	"syscall"

	"github.com/hanwen/go-fuse/v2/fs"
	"github.com/hanwen/go-fuse/v2/fuse"
)

// maxWriteBatch matches the host's 1 MiB request limit and amortizes the
// fixed round-trip latency over a full batch.
const maxWriteBatch = 1 << 20

func (b *backend) registerHandle(f *fileHandle) {
	b.mu.Lock()
	if b.handles == nil {
		b.handles = make(map[*fileHandle]struct{})
	}
	b.handles[f] = struct{}{}
	b.mu.Unlock()
}

func (b *backend) unregisterHandle(f *fileHandle) {
	b.mu.Lock()
	delete(b.handles, f)
	b.mu.Unlock()
}

const maxReadRecords = 16

func (b *backend) recordRead(f *fileHandle, offset int64, data []byte) {
	if len(data) == 0 {
		return
	}
	b.mu.Lock()
	defer b.mu.Unlock()
	if len(b.reads) >= maxReadRecords {
		copy(b.reads, b.reads[1:])
		b.reads[len(b.reads)-1] = readRecord{}
		b.reads = b.reads[:len(b.reads)-1]
	}
	b.reads = append(b.reads, readRecord{handle: f, offset: offset, data: data})
}

func (b *backend) matchRead(data []byte) (*fileHandle, int64, bool) {
	b.mu.Lock()
	defer b.mu.Unlock()
	for i := len(b.reads) - 1; i >= 0; i-- {
		record := b.reads[i]
		if len(record.data) != len(data) || len(data) == 0 {
			continue
		}
		if _, ok := b.handles[record.handle]; !ok {
			continue
		}
		if bytes.Equal(record.data, data) {
			return record.handle, record.offset, true
		}
	}
	return nil, 0, false
}

func (b *backend) handleOpen(f *fileHandle) bool {
	b.mu.Lock()
	defer b.mu.Unlock()
	_, ok := b.handles[f]
	return ok
}

func (b *backend) copyRange(ctx context.Context, src *fileHandle, srcOffset int64, dst *fileHandle, dstOffset int64, data []byte) syscall.Errno {
	sum := sha256.Sum256(data)
	args := url.Values{
		"src":       {src.id},
		"srcOffset": {strconv.FormatInt(srcOffset, 10)},
		"dst":       {dst.id},
		"dstOffset": {strconv.FormatInt(dstOffset, 10)},
		"length":    {strconv.Itoa(len(data))},
		"sha256":    {hex.EncodeToString(sum[:])},
	}
	body, errno := b.request(ctx, "copyrange", args)
	if errno != 0 {
		return errno
	}
	defer drainAndClose(body)
	var size uint32
	if json.NewDecoder(body).Decode(&size) != nil || uint64(size) != uint64(len(data)) {
		return syscall.EIO
	}
	return 0
}

func (b *backend) pathVersion(path string) uint64 {
	b.mu.Lock()
	defer b.mu.Unlock()
	return b.versions[path]
}

func (b *backend) bumpVersion(path string) {
	b.mu.Lock()
	if b.versions == nil {
		b.versions = make(map[string]uint64)
	}
	b.versions[path]++
	b.mu.Unlock()
}

func (b *backend) flushPath(ctx context.Context, path string, skip *fileHandle) syscall.Errno {
	b.mu.Lock()
	var pending []*fileHandle
	for h := range b.handles {
		if h != skip && h.path == path {
			pending = append(pending, h)
		}
	}
	b.mu.Unlock()
	for _, h := range pending {
		h.mu.Lock()
		var errno syscall.Errno
		if len(h.pending) > 0 {
			errno = h.flushLocked(ctx)
		}
		h.mu.Unlock()
		if errno != 0 {
			return errno
		}
	}
	return 0
}

func (b *backend) change(ctx context.Context, op string, args url.Values) syscall.Errno {
	if !b.writable {
		return syscall.EROFS
	}
	body, errno := b.request(ctx, op, args)
	if errno == 0 {
		drainAndClose(body)
	}
	return errno
}

func (n *node) Create(ctx context.Context, name string, flags, mode uint32, out *fuse.EntryOut) (*fs.Inode, fs.FileHandle, uint32, syscall.Errno) {
	if !valid(name) {
		return nil, nil, 0, syscall.EINVAL
	}
	child := path.Join(n.Path(n.Root()), name)
	file, options, errno := n.open(ctx, "create", child, flags)
	if errno != 0 {
		return nil, nil, 0, errno
	}
	f := file.(*fileHandle)
	var attr fuse.AttrOut
	if errno = f.Getattr(ctx, &attr); errno != 0 {
		f.Release(ctx)
		return nil, nil, 0, errno
	}
	out.Attr = attr.Attr
	return n.NewInode(ctx, &node{b: n.b}, fs.StableAttr{Mode: syscall.S_IFREG}), file, options, 0
}

func (n *node) Mkdir(ctx context.Context, name string, mode uint32, out *fuse.EntryOut) (*fs.Inode, syscall.Errno) {
	if !valid(name) {
		return nil, syscall.EINVAL
	}
	if errno := n.b.change(ctx, "mkdir", url.Values{"path": {path.Join(n.Path(n.Root()), name)}}); errno != 0 {
		return nil, errno
	}
	out.Mode = syscall.S_IFDIR | 0777
	return n.NewInode(ctx, &node{b: n.b}, fs.StableAttr{Mode: syscall.S_IFDIR}), 0
}

func (n *node) Unlink(ctx context.Context, name string) syscall.Errno {
	if !valid(name) {
		return syscall.EINVAL
	}
	child := path.Join(n.Path(n.Root()), name)
	if errno := n.b.flushPath(ctx, child, nil); errno != 0 {
		return errno
	}
	if errno := n.b.change(ctx, "unlink", url.Values{"path": {child}}); errno != 0 {
		return errno
	}
	n.b.bumpVersion(child)
	return 0
}

func (n *node) Rmdir(ctx context.Context, name string) syscall.Errno {
	if !valid(name) {
		return syscall.EINVAL
	}
	child := path.Join(n.Path(n.Root()), name)
	if errno := n.b.flushPath(ctx, child, nil); errno != 0 {
		return errno
	}
	if errno := n.b.change(ctx, "rmdir", url.Values{"path": {child}}); errno != 0 {
		return errno
	}
	n.b.bumpVersion(child)
	return 0
}

func (n *node) Rename(ctx context.Context, name string, parent fs.InodeEmbedder, newName string, flags uint32) syscall.Errno {
	if !valid(name) || !valid(newName) || flags != 0 {
		return syscall.EINVAL
	}
	from := path.Join(n.Path(n.Root()), name)
	to := path.Join(parent.EmbeddedInode().Path(n.Root()), newName)
	if errno := n.b.flushPath(ctx, from, nil); errno != 0 {
		return errno
	}
	if errno := n.b.flushPath(ctx, to, nil); errno != 0 {
		return errno
	}
	if errno := n.b.change(ctx, "rename", url.Values{"path": {from}, "to": {to}}); errno != 0 {
		return errno
	}
	n.b.bumpVersion(from)
	n.b.bumpVersion(to)
	return 0
}

func (n *node) Setattr(ctx context.Context, handle fs.FileHandle, in *fuse.SetAttrIn, out *fuse.AttrOut) syscall.Errno {
	size, hasSize := in.GetSize()
	if !hasSize {
		return syscall.ENOTSUP
	}
	args := url.Values{"size": {strconv.FormatUint(size, 10)}}
	op := "resize"
	if f, ok := handle.(*fileHandle); ok {
		if errno := f.b.flushPath(ctx, f.path, f); errno != 0 {
			return errno
		}
		f.mu.Lock()
		errno := f.flushLocked(ctx)
		f.mu.Unlock()
		if errno != 0 {
			return errno
		}
		op = "truncate"
		args.Set("handle", f.id)
	} else {
		path := n.Path(n.Root())
		if errno := n.b.flushPath(ctx, path, nil); errno != 0 {
			return errno
		}
		args.Set("path", path)
	}
	if errno := n.b.change(ctx, op, args); errno != 0 {
		return errno
	}
	if f, ok := handle.(*fileHandle); ok {
		f.mu.Lock()
		f.readBuf = nil
		f.readNext = -1
		f.mu.Unlock()
		n.b.bumpVersion(f.path)
	} else {
		n.b.bumpVersion(n.Path(n.Root()))
	}
	return n.Getattr(ctx, handle, out)
}

const maxServerCopyChunk = 4 << 20

func (b *backend) serverCopy(ctx context.Context, srcID string, srcOffset int64, dstID string, dstOffset int64, length int64) syscall.Errno {
	args := url.Values{
		"src":       {srcID},
		"srcOffset": {strconv.FormatInt(srcOffset, 10)},
		"dst":       {dstID},
		"dstOffset": {strconv.FormatInt(dstOffset, 10)},
		"length":    {strconv.FormatInt(length, 10)},
	}
	body, errno := b.request(ctx, "copyrange", args)
	if errno != 0 {
		return errno
	}
	defer drainAndClose(body)
	var size uint32
	if json.NewDecoder(body).Decode(&size) != nil || uint64(size) != uint64(length) {
		return syscall.EIO
	}
	return 0
}

func (n *node) CopyFileRange(ctx context.Context, fhIn fs.FileHandle, offIn uint64, out *fs.Inode, fhOut fs.FileHandle, offOut uint64, length uint64, flags uint64) (uint32, syscall.Errno) {
	src, srcOK := fhIn.(*fileHandle)
	dst, dstOK := fhOut.(*fileHandle)
	if !srcOK || !dstOK || flags != 0 || src == dst || src.path == dst.path {
		return 0, syscall.EINVAL
	}
	if !dst.writable {
		return 0, syscall.EBADF
	}
	const maxOffset = uint64(1<<63 - 1)
	if offIn > maxOffset || offOut > maxOffset || length > maxOffset-offIn || length > maxOffset-offOut {
		return 0, syscall.EINVAL
	}
	if length == 0 {
		return 0, 0
	}
	if length > 0xffffffff {
		length = 0xffffffff
	}
	if errno := n.b.flushPath(ctx, src.path, src); errno != 0 {
		return 0, errno
	}
	if errno := n.b.flushPath(ctx, dst.path, dst); errno != 0 {
		return 0, errno
	}
	src.mu.Lock()
	errno := src.flushLocked(ctx)
	src.mu.Unlock()
	if errno != 0 {
		return 0, errno
	}
	dst.mu.Lock()
	errno = dst.flushLocked(ctx)
	dst.mu.Unlock()
	if errno != 0 {
		return 0, errno
	}
	invalidated := false
	invalidate := func() {
		if invalidated {
			return
		}
		invalidated = true
		dst.mu.Lock()
		dst.readBuf = nil
		dst.readNext = -1
		dst.mu.Unlock()
		n.b.bumpVersion(dst.path)
	}
	copied := uint64(0)
	for copied < length {
		chunk := length - copied
		if chunk > maxServerCopyChunk {
			chunk = maxServerCopyChunk
		}
		errno = n.b.serverCopy(ctx, src.id, int64(offIn+copied), dst.id, int64(offOut+copied), int64(chunk))
		if errno != 0 {
			if copied > 0 {
				invalidate()
				return uint32(copied), 0
			}
			return 0, errno
		}
		copied += chunk
	}
	invalidate()
	return uint32(copied), 0
}

func (f *fileHandle) writeAll(ctx context.Context, data []byte, offset int64) syscall.Errno {
	for len(data) > 0 {
		body, errno := f.b.request(ctx, "write", url.Values{"handle": {f.id}, "offset": {strconv.FormatInt(offset, 10)}}, bytes.NewReader(data))
		if errno != 0 {
			return errno
		}
		var size uint32
		err := json.NewDecoder(body).Decode(&size)
		drainAndClose(body)
		if err != nil || size == 0 || uint64(size) > uint64(len(data)) {
			return syscall.EIO
		}
		data = data[size:]
		offset += int64(size)
	}
	return 0
}

func (f *fileHandle) flushLocked(ctx context.Context) syscall.Errno {
	if len(f.pending) == 0 {
		return 0
	}
	written := false
	if f.copyOK && f.copySrc != nil && f.b.handleOpen(f.copySrc) {
		if f.b.copyRange(ctx, f.copySrc, f.copyOffset, f, f.offset, f.pending) == 0 {
			written = true
		}
	}
	if !written {
		if errno := f.writeAll(ctx, f.pending, f.offset); errno != 0 {
			return errno
		}
	}
	f.offset += int64(len(f.pending))
	f.pending = f.pending[:0]
	f.copySrc = nil
	f.copyOffset = 0
	f.copyOK = false
	return 0
}

func (f *fileHandle) readRange(ctx context.Context, offset, length int64) ([]byte, syscall.Errno) {
	body, errno := f.b.request(ctx, "read", url.Values{
		"handle": {f.id},
		"offset": {strconv.FormatInt(offset, 10)},
		"length": {strconv.FormatInt(length, 10)},
	})
	if errno != 0 {
		return nil, errno
	}
	defer drainAndClose(body)
	buf := make([]byte, length)
	count := 0
	for count < len(buf) {
		read, err := body.Read(buf[count:])
		count += read
		if err == io.EOF {
			break
		}
		if err != nil || read == 0 {
			return nil, syscall.EIO
		}
	}
	return buf[:count], 0
}

func (f *fileHandle) Write(ctx context.Context, data []byte, offset int64) (uint32, syscall.Errno) {
	if !f.writable {
		return 0, syscall.EBADF
	}
	if len(data) == 0 {
		return 0, 0
	}
	f.mu.Lock()
	defer f.mu.Unlock()
	if len(f.pending) > 0 && offset != f.offset+int64(len(f.pending)) {
		if errno := f.flushLocked(ctx); errno != 0 {
			return 0, errno
		}
	}
	if len(f.pending)+len(data) > maxWriteBatch {
		if errno := f.flushLocked(ctx); errno != 0 {
			return 0, errno
		}
	}
	if len(data) > maxWriteBatch {
		if errno := f.writeAll(ctx, data, offset); errno != 0 {
			return 0, errno
		}
	} else {
		src, srcOffset, matched := f.b.matchRead(data)
		if len(f.pending) > 0 {
			canExtend := false
			if f.copyOK {
				canExtend = matched && f.copySrc == src && srcOffset == f.copyOffset+int64(len(f.pending))
			} else {
				canExtend = !matched
			}
			if !canExtend {
				if errno := f.flushLocked(ctx); errno != 0 {
					return 0, errno
				}
			}
		}
		if len(f.pending) == 0 {
			f.offset = offset
			f.copySrc = src
			f.copyOffset = srcOffset
			f.copyOK = matched
		}
		f.pending = append(f.pending, data...)
	}
	f.readBuf = nil
	f.readNext = -1
	f.b.bumpVersion(f.path)
	return uint32(len(data)), 0
}

func (f *fileHandle) Fsync(ctx context.Context, flags uint32) syscall.Errno {
	if !f.writable {
		return 0
	}
	if errno := f.b.flushPath(ctx, f.path, f); errno != 0 {
		return errno
	}
	f.mu.Lock()
	defer f.mu.Unlock()
	if errno := f.flushLocked(ctx); errno != 0 {
		return errno
	}
	return f.b.change(ctx, "sync", url.Values{"handle": {f.id}})
}

// Fsync also receives directory handles. Metadata changes are completed
// synchronously by the host, and Windows cannot flush a read-only directory
// handle, so acknowledge directory sync instead of returning EOPNOTSUPP.
func (n *node) Fsync(ctx context.Context, handle fs.FileHandle, flags uint32) syscall.Errno {
	if f, ok := handle.(*fileHandle); ok {
		return f.Fsync(ctx, flags)
	}
	return 0
}

func (f *fileHandle) Flush(ctx context.Context) syscall.Errno {
	return f.Fsync(ctx, 0)
}
