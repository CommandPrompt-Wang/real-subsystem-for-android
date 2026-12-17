// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

//go:build linux

package main

import (
	"bufio"
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"net"
	"net/http"
	"net/url"
	"os"
	"os/signal"
	"path"
	"strconv"
	"strings"
	"syscall"
	"time"

	"github.com/hanwen/go-fuse/v2/fs"
	"github.com/hanwen/go-fuse/v2/fuse"
)

type backend struct {
	client   http.Client
	token    string
	writable bool
}

func (b *backend) request(ctx context.Context, operation string, args url.Values, payload ...io.Reader) (io.ReadCloser, syscall.Errno) {
	method := http.MethodGet
	switch operation {
	case "open", "close", "create", "mkdir", "unlink", "rmdir", "rename", "write", "sync", "truncate", "resize":
		method = http.MethodPost
	}
	var input io.Reader
	if len(payload) != 0 {
		input = payload[0]
	}
	req, err := http.NewRequestWithContext(ctx, method, "http://host/"+operation+"?"+args.Encode(), input)
	if err != nil {
		return nil, syscall.EINVAL
	}
	req.Header.Set("Authorization", "Bearer "+b.token)
	res, err := b.client.Do(req)
	if err != nil {
		return nil, syscall.EIO
	}
	if res.StatusCode == http.StatusOK {
		return res.Body, 0
	}
	res.Body.Close()
	switch res.StatusCode {
	case 404:
		return nil, syscall.ENOENT
	case 401, 403:
		return nil, syscall.EACCES
	case 400:
		return nil, syscall.EINVAL
	case 405:
		return nil, syscall.EROFS
	case 409:
		return nil, syscall.EEXIST
	case 412:
		return nil, syscall.EXDEV
	case 423:
		return nil, syscall.ENOTEMPTY
	case 424:
		return nil, syscall.EBUSY
	case 507:
		return nil, syscall.ENOSPC
	case 416:
		return nil, syscall.ERANGE
	}
	return nil, syscall.EIO
}

func (b *backend) metadata(ctx context.Context, op, name string, dst any) syscall.Errno {
	body, errno := b.request(ctx, op, url.Values{"path": {name}})
	if errno != 0 {
		return errno
	}
	defer body.Close()
	if err := json.NewDecoder(io.LimitReader(body, 32<<20)).Decode(dst); err != nil {
		return syscall.EIO
	}
	return 0
}

type entry struct {
	Name string
	Size int64
	Dir  bool
}

func (e entry) mode() uint32 {
	if e.Dir {
		return syscall.S_IFDIR | 0555
	}
	return syscall.S_IFREG | 0444
}

func (e entry) attr(a *fuse.Attr, writable bool) {
	a.Mode = e.mode()
	if writable {
		a.Mode |= 0222
	}
	if e.Size > 0 && !e.Dir {
		a.Size = uint64(e.Size)
	}
}

type node struct {
	fs.Inode
	b *backend
}

func valid(s string) bool {
	return s != "" && s != "." && s != ".." && !strings.ContainsAny(s, "/\\\x00")
}

func (n *node) Lookup(ctx context.Context, name string, out *fuse.EntryOut) (*fs.Inode, syscall.Errno) {
	if !valid(name) {
		return nil, syscall.ENOENT
	}
	child := path.Join(n.Path(n.Root()), name)
	var e entry
	if errno := n.b.metadata(ctx, "stat", child, &e); errno != 0 {
		return nil, errno
	}
	e.attr(&out.Attr, n.b.writable)
	return n.NewInode(ctx, &node{b: n.b}, fs.StableAttr{Mode: e.mode() & syscall.S_IFMT}), 0
}

func (n *node) Getattr(ctx context.Context, handle fs.FileHandle, out *fuse.AttrOut) syscall.Errno {
	if f, ok := handle.(*fileHandle); ok {
		return f.Getattr(ctx, out)
	}
	var e entry
	if errno := n.b.metadata(ctx, "stat", n.Path(n.Root()), &e); errno != 0 {
		return errno
	}
	e.attr(&out.Attr, n.b.writable)
	return 0
}

func (n *node) Readdir(ctx context.Context) (fs.DirStream, syscall.Errno) {
	var entries []entry
	if errno := n.b.metadata(ctx, "list", n.Path(n.Root()), &entries); errno != 0 {
		return nil, errno
	}
	result := make([]fuse.DirEntry, 0, len(entries))
	for _, e := range entries {
		if valid(e.Name) {
			result = append(result, fuse.DirEntry{Name: e.Name, Mode: e.mode()})
		}
	}
	return fs.NewListDirStream(result), 0
}

func (n *node) Open(ctx context.Context, flags uint32) (fs.FileHandle, uint32, syscall.Errno) {
	return n.open(ctx, "open", n.Path(n.Root()), flags)
}

func (n *node) open(ctx context.Context, op, name string, flags uint32) (fs.FileHandle, uint32, syscall.Errno) {
	if !n.b.writable && flags&syscall.O_ACCMODE != syscall.O_RDONLY {
		return nil, 0, syscall.EROFS
	}
	args := url.Values{"path": {name}, "access": {strconv.FormatUint(uint64(flags&syscall.O_ACCMODE), 10)}}
	if flags&syscall.O_TRUNC != 0 {
		args.Set("truncate", "1")
	}
	if flags&syscall.O_EXCL != 0 {
		args.Set("exclusive", "1")
	}
	body, errno := n.b.request(ctx, op, args)
	if errno != 0 {
		return nil, 0, errno
	}
	defer body.Close()
	var id string
	if err := json.NewDecoder(io.LimitReader(body, 1024)).Decode(&id); err != nil || id == "" {
		return nil, 0, syscall.EIO
	}
	return &fileHandle{b: n.b, id: id, writable: flags&syscall.O_ACCMODE != syscall.O_RDONLY}, fuse.FOPEN_DIRECT_IO, 0
}

type fileHandle struct {
	b        *backend
	id       string
	writable bool
}

func (f *fileHandle) Release(ctx context.Context) syscall.Errno {
	body, errno := f.b.request(context.WithoutCancel(ctx), "close", url.Values{"handle": {f.id}})
	if errno == 0 {
		body.Close()
	}
	return errno
}
func (f *fileHandle) Getattr(ctx context.Context, out *fuse.AttrOut) syscall.Errno {
	body, errno := f.b.request(ctx, "fstat", url.Values{"handle": {f.id}})
	if errno != 0 {
		return errno
	}
	defer body.Close()
	var e entry
	if err := json.NewDecoder(body).Decode(&e); err != nil {
		return syscall.EIO
	}
	e.attr(&out.Attr, f.b.writable)
	return 0
}
func (f *fileHandle) Read(ctx context.Context, dest []byte, offset int64) (fuse.ReadResult, syscall.Errno) {
	body, errno := f.b.request(ctx, "read", url.Values{"handle": {f.id}, "offset": {strconv.FormatInt(offset, 10)}, "length": {strconv.Itoa(len(dest))}})
	if errno != 0 {
		return nil, errno
	}
	defer body.Close()
	count := 0
	for count < len(dest) {
		read, err := body.Read(dest[count:])
		count += read
		if err == io.EOF {
			break
		}
		if err != nil || read == 0 {
			return nil, syscall.EIO
		}
	}
	return fuse.ReadResultData(dest[:count]), 0
}

func (b *backend) alive(ctx context.Context) bool {
	body, errno := b.request(ctx, "alive", nil)
	if errno != 0 {
		return false
	}
	body.Close()
	return true
}

func run() error {
	if len(os.Args) != 3 {
		return errors.New("expected mount path and abstract socket name")
	}
	mountPath, socket := os.Args[1], os.Args[2]
	input := bufio.NewReaderSize(os.Stdin, 1024)
	token, err := input.ReadSlice('\n')
	if err != nil {
		return errors.New("missing session token")
	}
	b := &backend{token: strings.TrimSpace(string(token))}
	if b.token == "" {
		return errors.New("empty session token")
	}
	ctx, stop := signal.NotifyContext(context.Background(), syscall.SIGTERM, syscall.SIGINT, syscall.SIGHUP)
	defer stop()
	go func() {
		_, _ = io.Copy(io.Discard, input)
		stop()
	}()
	b.client = http.Client{
		Timeout:       5 * time.Second,
		CheckRedirect: func(*http.Request, []*http.Request) error { return http.ErrUseLastResponse },
		Transport: &http.Transport{
			MaxConnsPerHost: 32,
			DialContext: func(ctx context.Context, _, _ string) (net.Conn, error) {
				return (&net.Dialer{}).DialContext(ctx, "unix", "@"+socket)
			},
		},
	}
	defer b.client.CloseIdleConnections()
	if !b.alive(ctx) {
		return errors.New("storage backend unavailable")
	}
	mountFlags := uintptr(syscall.MS_NODEV | syscall.MS_NOEXEC | syscall.MS_NOSUID)
	if body, errno := b.request(ctx, "writable", nil); errno == 0 {
		body.Close()
		b.writable = true
	} else {
		mountFlags |= syscall.MS_RDONLY
	}
	server, err := fs.Mount(mountPath, &node{b: b}, &fs.Options{MountOptions: fuse.MountOptions{FsName: "Windows", AllowOther: true, DirectMountStrict: true, DirectMountFlags: mountFlags}})
	if err != nil {
		return err
	}
	fmt.Println("READY")
	tick := time.NewTicker(time.Second)
	defer tick.Stop()
monitor:
	for {
		select {
		case <-ctx.Done():
			break monitor
		case <-tick.C:
			if !b.alive(ctx) {
				break monitor
			}
		}
	}
	if err := server.Unmount(); err != nil {
		return syscall.Unmount(mountPath, syscall.MNT_DETACH)
	}
	return nil
}

func main() {
	if err := run(); err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
}
