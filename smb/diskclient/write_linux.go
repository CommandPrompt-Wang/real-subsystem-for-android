// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

//go:build linux

package main

import (
	"bytes"
	"context"
	"encoding/json"
	"net/url"
	"path"
	"strconv"
	"syscall"

	"github.com/hanwen/go-fuse/v2/fs"
	"github.com/hanwen/go-fuse/v2/fuse"
)

func (b *backend) change(ctx context.Context, op string, args url.Values) syscall.Errno {
	if !b.writable {
		return syscall.EROFS
	}
	body, errno := b.request(ctx, op, args)
	if errno == 0 {
		body.Close()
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
	return n.b.change(ctx, "unlink", url.Values{"path": {path.Join(n.Path(n.Root()), name)}})
}

func (n *node) Rmdir(ctx context.Context, name string) syscall.Errno {
	if !valid(name) {
		return syscall.EINVAL
	}
	return n.b.change(ctx, "rmdir", url.Values{"path": {path.Join(n.Path(n.Root()), name)}})
}

func (n *node) Rename(ctx context.Context, name string, parent fs.InodeEmbedder, newName string, flags uint32) syscall.Errno {
	if !valid(name) || !valid(newName) || flags != 0 {
		return syscall.EINVAL
	}
	return n.b.change(ctx, "rename", url.Values{"path": {path.Join(n.Path(n.Root()), name)}, "to": {path.Join(parent.EmbeddedInode().Path(n.Root()), newName)}})
}

func (n *node) Setattr(ctx context.Context, handle fs.FileHandle, in *fuse.SetAttrIn, out *fuse.AttrOut) syscall.Errno {
	size, hasSize := in.GetSize()
	if !hasSize {
		return syscall.ENOTSUP
	}
	args := url.Values{"size": {strconv.FormatUint(size, 10)}}
	op := "resize"
	if f, ok := handle.(*fileHandle); ok {
		op = "truncate"
		args.Set("handle", f.id)
	} else {
		args.Set("path", n.Path(n.Root()))
	}
	if errno := n.b.change(ctx, op, args); errno != 0 {
		return errno
	}
	return n.Getattr(ctx, handle, out)
}

func (f *fileHandle) Write(ctx context.Context, data []byte, offset int64) (uint32, syscall.Errno) {
	if !f.writable {
		return 0, syscall.EBADF
	}
	body, errno := f.b.request(ctx, "write", url.Values{"handle": {f.id}, "offset": {strconv.FormatInt(offset, 10)}}, bytes.NewReader(data))
	if errno != 0 {
		return 0, errno
	}
	defer body.Close()
	var size uint32
	if json.NewDecoder(body).Decode(&size) != nil || uint64(size) > uint64(len(data)) {
		return 0, syscall.EIO
	}
	return size, 0
}

func (f *fileHandle) Fsync(ctx context.Context, flags uint32) syscall.Errno {
	if !f.writable {
		return 0
	}
	return f.b.change(ctx, "sync", url.Values{"handle": {f.id}})
}

func (f *fileHandle) Flush(ctx context.Context) syscall.Errno {
	return f.Fsync(ctx, 0)
}
