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
	"path/filepath"
	"strconv"
	"strings"
	"sync"
	"syscall"
	"time"

	"github.com/hanwen/go-fuse/v2/fs"
	"github.com/hanwen/go-fuse/v2/fuse"
	"golang.org/x/sys/unix"
)

type readRecord struct {
	handle *fileHandle
	offset int64
	data   []byte
}

type backend struct {
	client   http.Client
	token    string
	writable bool
	mu       sync.Mutex
	handles  map[*fileHandle]struct{}
	versions map[string]uint64
	reads    []readRecord
}

func drainAndClose(body io.ReadCloser) {
	_, _ = io.Copy(io.Discard, body)
	body.Close()
}

func (b *backend) request(ctx context.Context, operation string, args url.Values, payload ...io.Reader) (io.ReadCloser, syscall.Errno) {
	method := http.MethodGet
	switch operation {
	case "open", "close", "create", "mkdir", "unlink", "rmdir", "rename", "write", "sync", "truncate", "resize", "copyrange":
		method = http.MethodPost
	}
	var input io.Reader
	if len(payload) != 0 {
		input = payload[0]
	}
	// FUSE interrupt signals (for example Go runtime preemption or Android
	// app signals) must not abort a write or read that may already be in
	// flight on the host. Individual requests are bounded by the HTTP
	// client's timeout instead.
	req, err := http.NewRequestWithContext(context.WithoutCancel(ctx), method, "http://host/"+operation+"?"+args.Encode(), input)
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
	drainAndClose(res.Body)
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
	defer drainAndClose(body)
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
	if errno := n.b.flushPath(ctx, child, nil); errno != 0 {
		return nil, errno
	}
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
	path := n.Path(n.Root())
	if errno := n.b.flushPath(ctx, path, nil); errno != 0 {
		return errno
	}
	var e entry
	if errno := n.b.metadata(ctx, "stat", path, &e); errno != 0 {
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
	if errno := n.b.flushPath(ctx, name, nil); errno != 0 {
		return nil, 0, errno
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
	defer drainAndClose(body)
	var id string
	if err := json.NewDecoder(io.LimitReader(body, 1024)).Decode(&id); err != nil || id == "" {
		return nil, 0, syscall.EIO
	}
	f := &fileHandle{b: n.b, id: id, path: name, writable: flags&syscall.O_ACCMODE != syscall.O_RDONLY, readNext: -1}
	n.b.registerHandle(f)
	return f, fuse.FOPEN_DIRECT_IO, 0
}

type fileHandle struct {
	b           *backend
	id          string
	path        string
	writable    bool
	mu          sync.Mutex
	offset      int64
	pending     []byte
	copySrc     *fileHandle
	copyOffset  int64
	copyOK      bool
	readOffset  int64
	readBuf     []byte
	readVersion uint64
	readNext    int64
}

func (f *fileHandle) Release(ctx context.Context) syscall.Errno {
	defer f.b.unregisterHandle(f)
	f.mu.Lock()
	var flushErr syscall.Errno
	if f.writable {
		flushErr = f.flushLocked(context.WithoutCancel(ctx))
	}
	f.mu.Unlock()
	body, errno := f.b.request(context.WithoutCancel(ctx), "close", url.Values{"handle": {f.id}})
	if errno == 0 {
		drainAndClose(body)
	}
	if flushErr != 0 {
		return flushErr
	}
	return errno
}
func (f *fileHandle) Getattr(ctx context.Context, out *fuse.AttrOut) syscall.Errno {
	if errno := f.b.flushPath(ctx, f.path, f); errno != 0 {
		return errno
	}
	f.mu.Lock()
	defer f.mu.Unlock()
	body, errno := f.b.request(ctx, "fstat", url.Values{"handle": {f.id}})
	if errno != 0 {
		return errno
	}
	defer drainAndClose(body)
	var e entry
	if err := json.NewDecoder(body).Decode(&e); err != nil {
		return syscall.EIO
	}
	if f.writable && len(f.pending) > 0 {
		if end := f.offset + int64(len(f.pending)); e.Size < end {
			e.Size = end
		}
	}
	e.attr(&out.Attr, f.b.writable)
	return 0
}
func (f *fileHandle) Read(ctx context.Context, dest []byte, offset int64) (fuse.ReadResult, syscall.Errno) {
	if len(dest) == 0 {
		return fuse.ReadResultData(nil), 0
	}
	if errno := f.b.flushPath(ctx, f.path, f); errno != 0 {
		return nil, errno
	}
	f.mu.Lock()
	defer f.mu.Unlock()
	if errno := f.flushLocked(ctx); errno != 0 {
		return nil, errno
	}
	version := f.b.pathVersion(f.path)
	if f.readVersion != version {
		f.readBuf = nil
		f.readNext = -1
		f.readVersion = version
	}
	size := int64(len(dest))
	if offset >= f.readOffset && offset < f.readOffset+int64(len(f.readBuf)) {
		rel := offset - f.readOffset
		avail := int64(len(f.readBuf)) - rel
		n := size
		if n > avail {
			n = avail
		}
		f.readNext = offset + n
		result := f.readBuf[rel : rel+n]
		if f.b.writable {
			f.b.recordRead(f, offset, result)
		}
		return fuse.ReadResultData(result), 0
	}
	fetch := size
	// Continue a sequential read with a larger host fetch, then serve small
	// caller reads from the in-memory window.
	if f.readNext >= 0 && offset == f.readNext && fetch < maxWriteBatch {
		fetch = maxWriteBatch
	}
	if fetch > maxWriteBatch {
		fetch = maxWriteBatch
	}
	data, errno := f.readRange(ctx, offset, fetch)
	if errno != 0 {
		return nil, errno
	}
	f.readVersion = version
	f.readOffset = offset
	f.readBuf = data
	if len(data) == 0 {
		f.readNext = offset
		return fuse.ReadResultData(nil), 0
	}
	n := size
	if n > int64(len(data)) {
		n = int64(len(data))
	}
	f.readNext = offset + n
	result := data[:n]
	if f.b.writable {
		f.b.recordRead(f, offset, result)
	}
	return fuse.ReadResultData(result), 0
}

func (b *backend) alive(ctx context.Context) bool {
	body, errno := b.request(ctx, "alive", nil)
	if errno != 0 {
		return false
	}
	drainAndClose(body)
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
			MaxConnsPerHost:     32,
			MaxIdleConns:        32,
			MaxIdleConnsPerHost: 32,
			IdleConnTimeout:     30 * time.Second,
			DisableCompression:  true,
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
		drainAndClose(body)
		b.writable = true
	} else {
		mountFlags |= syscall.MS_RDONLY
	}
	server, err := fs.Mount(mountPath, &node{b: b}, &fs.Options{MountOptions: fuse.MountOptions{
		FsName: "Windows", AllowOther: true, DirectMountStrict: true, DirectMountFlags: mountFlags,
		MaxWrite: 1 << 20, MaxReadAhead: 1 << 20,
	}})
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

func copyFile(srcPath, dstPath string) error {
	srcInfo, err := os.Stat(srcPath)
	if err != nil {
		return err
	}
	if srcInfo.IsDir() {
		return errors.New("source is a directory")
	}
	srcAbs, srcErr := filepath.Abs(srcPath)
	dstAbs, dstErr := filepath.Abs(dstPath)
	if srcErr == nil && dstErr == nil && srcAbs == dstAbs {
		return errors.New("source and destination are the same file")
	}
	if resolved, err := filepath.EvalSymlinks(dstPath); err == nil {
		if srcResolved, err := filepath.EvalSymlinks(srcPath); err == nil && srcResolved == resolved {
			return errors.New("source and destination are the same file")
		}
		if dstInfo, err := os.Stat(resolved); err == nil && os.SameFile(srcInfo, dstInfo) {
			return errors.New("source and destination are the same file")
		}
	}
	in, err := os.Open(srcPath)
	if err != nil {
		return err
	}
	defer in.Close()
	out, err := os.OpenFile(dstPath, os.O_CREATE|os.O_TRUNC|os.O_WRONLY, 0666)
	if err != nil {
		return err
	}
	defer out.Close()
	inFd, outFd := int(in.Fd()), int(out.Fd())
	srcOff, dstOff := int64(0), int64(0)
	const chunk = 64 << 20
	fallback := false
	for {
		n, copyErr := unix.CopyFileRange(inFd, &srcOff, outFd, &dstOff, chunk, 0)
		if copyErr != nil {
			if errors.Is(copyErr, unix.EINTR) {
				continue
			}
			if errors.Is(copyErr, unix.EOPNOTSUPP) || errors.Is(copyErr, unix.ENOSYS) ||
				errors.Is(copyErr, unix.EXDEV) || errors.Is(copyErr, unix.EINVAL) || errors.Is(copyErr, unix.EBADF) {
				fallback = true
				break
			}
			return copyErr
		}
		if n == 0 {
			break
		}
	}
	if fallback {
		if _, err := in.Seek(srcOff, io.SeekStart); err != nil {
			return err
		}
		if _, err := out.Seek(dstOff, io.SeekStart); err != nil {
			return err
		}
		if _, err := io.Copy(out, in); err != nil {
			return err
		}
	}
	return out.Sync()
}

func main() {
	if len(os.Args) == 4 && os.Args[1] == "--copy" {
		if err := copyFile(os.Args[2], os.Args[3]); err != nil {
			fmt.Fprintln(os.Stderr, err)
			os.Exit(1)
		}
		return
	}
	if err := run(); err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
}
