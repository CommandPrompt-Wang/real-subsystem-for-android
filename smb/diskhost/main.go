// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

//go:build windows

package main

import (
	"bufio"
	"crypto/rand"
	"crypto/subtle"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"io/fs"
	"log"
	mathrand "math/rand"
	"net"
	"net/http"
	"os"
	"path/filepath"
	"sort"
	"strconv"
	"strings"
	"sync"
	"syscall"
	"time"
)

type entry struct {
	Name string `json:"name"`
	Size int64  `json:"size"`
	Dir  bool   `json:"dir"`
}

type export struct {
	roots    map[string]*os.Root
	token    string
	mu       sync.Mutex
	handles  map[string]*os.File
	closed   bool
	writable bool
}

func allowedName(s string) bool {
	return s != "" && filepath.IsLocal(s) && !strings.ContainsAny(s, "/\\:*?\"<>|") && !strings.HasSuffix(s, ".") && !strings.HasSuffix(s, " ") && s != "." && s != ".." && !strings.ContainsFunc(s, func(r rune) bool { return r < 32 })
}

func allowedFile(st fs.FileInfo) bool {
	raw, ok := st.Sys().(*syscall.Win32FileAttributeData)
	return ok && raw.FileAttributes&syscall.FILE_ATTRIBUTE_REPARSE_POINT == 0 && (st.IsDir() || st.Mode().IsRegular())
}

// Pin each directory before descending. Identity checks also cover concurrent
// replacements between inspecting an entry and opening it.
func (e *export) open(p string) (*os.File, error) {
	parts := strings.Split(p, "/")
	root := e.roots[parts[0]]
	if root == nil {
		return nil, fs.ErrNotExist
	}
	current := root
	defer func() {
		if current != root {
			current.Close()
		}
	}()
	for i, name := range parts[1:] {
		if !allowedName(name) {
			return nil, fs.ErrPermission
		}
		before, err := current.Lstat(name)
		if err != nil {
			return nil, err
		}
		if !allowedFile(before) {
			return nil, fs.ErrPermission
		}
		if i == len(parts)-2 {
			f, err := current.Open(name)
			if err != nil {
				return nil, err
			}
			st, err := f.Stat()
			if err != nil || !os.SameFile(before, st) {
				f.Close()
				return nil, fs.ErrPermission
			}
			return f, nil
		}
		next, err := current.OpenRoot(name)
		if err != nil {
			return nil, err
		}
		st, err := next.Stat(".")
		if err != nil || !os.SameFile(before, st) {
			next.Close()
			return nil, fs.ErrPermission
		}
		if current != root {
			current.Close()
		}
		current = next
	}
	return current.Open(".")
}

func fail(w http.ResponseWriter, err error) {
	status := http.StatusInternalServerError
	switch {
	case errors.Is(err, fs.ErrExist):
		status = 409
	case errors.Is(err, errCrossNode):
		status = 412
	case errors.Is(err, syscall.Errno(145)):
		status = 423
	case errors.Is(err, syscall.Errno(32)), errors.Is(err, syscall.Errno(33)):
		status = 424
	case errors.Is(err, syscall.Errno(112)):
		status = 507
	case errors.Is(err, fs.ErrNotExist):
		status = 404
	case errors.Is(err, fs.ErrPermission):
		status = 403
	case errors.Is(err, fs.ErrInvalid):
		status = 400
	}
	http.Error(w, http.StatusText(status), status)
}
func reply(w http.ResponseWriter, v any) {
	w.Header().Set("Content-Type", "application/json")
	json.NewEncoder(w).Encode(v)
}
func (e *export) ServeHTTP(w http.ResponseWriter, r *http.Request) {
	if subtle.ConstantTimeCompare([]byte(r.Header.Get("Authorization")), []byte("Bearer "+e.token)) != 1 {
		http.Error(w, "unauthorized", 401)
		return
	}
	method := http.MethodGet
	if r.URL.Path == "/open" || r.URL.Path == "/close" || mutation(r.URL.Path) {
		method = http.MethodPost
	}
	if r.Method != method {
		http.Error(w, "method not allowed", 405)
		return
	}
	if mutation(r.URL.Path) && !e.writable {
		http.Error(w, "read-only export", 405)
		return
	}
	p := r.URL.Query().Get("path")
	if r.URL.Path == "/writable" {
		if !e.writable {
			http.NotFound(w, r)
		}
		return
	}
	if r.URL.Path == "/alive" {
		return
	}
	if r.URL.Path == "/copyrange" {
		e.copyRange(w, r)
		return
	}
	if r.URL.Path == "/read" || r.URL.Path == "/close" || r.URL.Path == "/fstat" || r.URL.Path == "/write" || r.URL.Path == "/sync" || r.URL.Path == "/truncate" {
		id := r.URL.Query().Get("handle")
		e.mu.Lock()
		f := e.handles[id]
		if r.URL.Path == "/close" {
			delete(e.handles, id)
		}
		e.mu.Unlock()
		if f == nil {
			fail(w, fs.ErrNotExist)
			return
		}
		switch r.URL.Path {
		case "/read":
			readRange(w, r, f)
		case "/write", "/sync", "/truncate":
			changeHandle(w, r, f)
		case "/close":
			f.Close()
		case "/fstat":
			st, err := f.Stat()
			if err != nil {
				fail(w, err)
				return
			}
			reply(w, entry{Name: st.Name(), Size: st.Size()})
		}
		return
	}
	if p == "" {
		switch r.URL.Path {
		case "/list":
			nodes := make([]entry, 0, len(e.roots))
			for name := range e.roots {
				nodes = append(nodes, entry{Name: name, Dir: true})
			}
			sort.Slice(nodes, func(i, j int) bool { return nodes[i].Name < nodes[j].Name })
			reply(w, nodes)
		case "/stat":
			reply(w, entry{Dir: true})
		default:
			fail(w, fs.ErrInvalid)
		}
		return
	}
	if r.URL.Path == "/open" && r.URL.Query().Get("access") != "" || mutation(r.URL.Path) {
		e.changePath(w, r, p)
		return
	}
	f, err := e.open(p)
	if err != nil {
		fail(w, err)
		return
	}
	if r.URL.Path == "/open" {
		e.keep(w, f)
		return
	}
	defer f.Close()
	st, err := f.Stat()
	if err != nil {
		fail(w, err)
		return
	}
	switch r.URL.Path {
	case "/stat":
		name := p[strings.LastIndexByte(p, '/')+1:]
		reply(w, entry{name, st.Size(), st.IsDir()})
	case "/list":
		if !st.IsDir() {
			fail(w, fs.ErrInvalid)
			return
		}
		items, err := f.Readdir(-1)
		if err != nil {
			fail(w, err)
			return
		}
		out := make([]entry, 0, len(items))
		for _, it := range items {
			if allowedName(it.Name()) && allowedFile(it) {
				out = append(out, entry{it.Name(), it.Size(), it.IsDir()})
			}
		}
		reply(w, out)
	default:
		fail(w, fs.ErrNotExist)
	}
}

func readRange(w http.ResponseWriter, r *http.Request, f *os.File) {
	offset, a := strconv.ParseInt(r.URL.Query().Get("offset"), 10, 64)
	n, b := strconv.ParseInt(r.URL.Query().Get("length"), 10, 64)
	if a != nil || b != nil || offset < 0 || n < 0 || n > 1<<20 {
		fail(w, fs.ErrInvalid)
		return
	}
	buf := make([]byte, n)
	count, err := f.ReadAt(buf, offset)
	if err != nil && err != io.EOF {
		fail(w, err)
		return
	}
	w.Header().Set("Content-Type", "application/octet-stream")
	w.Write(buf[:count])
}

func (e *export) keep(w http.ResponseWriter, f *os.File) {
	st, err := f.Stat()
	if err != nil || !st.Mode().IsRegular() {
		f.Close()
		fail(w, fs.ErrInvalid)
		return
	}
	e.mu.Lock()
	defer e.mu.Unlock()
	if e.closed || len(e.handles) >= 4096 {
		f.Close()
		http.Error(w, "too many open files", 503)
		return
	}
	if e.handles == nil {
		e.handles = make(map[string]*os.File)
	}
	id := rand.Text()
	e.handles[id] = f
	reply(w, id)
}
func (e *export) closeHandles() {
	e.mu.Lock()
	defer e.mu.Unlock()
	e.closed = true
	for id, f := range e.handles {
		delete(e.handles, id)
		f.Close()
	}
}
func run() error {
	if len(os.Args) != 2 && len(os.Args) != 5 {
		return errors.New("expected directory [adb serial socketName]")
	}
	in := bufio.NewReaderSize(os.Stdin, 1<<20)
	line, err := in.ReadSlice('\n')
	if err != nil {
		return errors.New("missing session token")
	}
	token := strings.TrimSpace(string(line))
	if len(token) < 32 {
		return errors.New("invalid session token")
	}
	paths := make(map[string]string)
	if os.Args[1] == "--nodes" || os.Args[1] == "--nodes-rw" {
		line, err := in.ReadSlice('\n')
		if err != nil || json.Unmarshal(line, &paths) != nil || len(paths) == 0 {
			return errors.New("invalid export nodes")
		}
	} else {
		abs, err := filepath.Abs(os.Args[1])
		if err != nil {
			return err
		}
		vol := strings.ToLower(filepath.VolumeName(abs))
		if len(vol) != 2 || vol[1] != ':' {
			return errors.New("expected a local drive directory")
		}
		paths[vol[:1]] = abs
	}
	roots := make(map[string]*os.Root, len(paths))
	defer func() {
		for _, root := range roots {
			root.Close()
		}
	}()
	for name, path := range paths {
		if name == "" || name == "." || name == ".." || strings.ContainsAny(name, "/\\\x00") || len(name) > 255 {
			return fmt.Errorf("invalid node name %q", name)
		}
		vol := strings.ToLower(filepath.VolumeName(path))
		if !filepath.IsAbs(path) || len(vol) != 2 || vol[1] != ':' || vol[0] < 'a' || vol[0] > 'z' {
			return fmt.Errorf("node %q requires a local drive directory", name)
		}
		root, err := os.OpenRoot(path)
		if err != nil {
			return fmt.Errorf("node %q: %w", name, err)
		}
		roots[name] = root
	}
	listener, err := listenLoopback()
	if err != nil {
		return err
	}
	handler := &export{roots: roots, token: token, writable: os.Args[1] == "--nodes-rw"}
	defer listener.Close()
	port := listener.Addr().(*net.TCPAddr).Port
	if len(os.Args) == 5 {
		cleanup, err := openTunnel(os.Args[2], os.Args[3], os.Args[4], port)
		if err != nil {
			return err
		}
		defer cleanup()
	}
	defer handler.closeHandles()
	server := http.Server{Handler: handler, ReadHeaderTimeout: 5 * time.Second, ReadTimeout: 15 * time.Second, IdleTimeout: 30 * time.Second, WriteTimeout: 30 * time.Second, MaxHeaderBytes: 8192}
	go func() { io.Copy(io.Discard, in); listener.Close() }()
	fmt.Printf("READY %d\n", port)
	err = server.Serve(listener)
	server.Close()
	if errors.Is(err, net.ErrClosed) {
		return nil
	}
	return err
}
func main() {
	if err := run(); err != nil {
		log.Fatal(err)
	}
}

// wsaEACCES 是 Windows 上 bind/connect 被系统拒绝时的错误码（10013）。
const wsaEACCES = 10013

// envLoopbackPort 是 app 递进来的端口：它先读 `netsh ... excludedportrange`，
// 避开系统保留段再选一个真能绑上的端口。
const envLoopbackPort = "RS4A_LOOPBACK_PORT"

// listenLoopback 绑定一个本地端口。
//
// 先试 app 指定的端口（它已经避开系统保留段），失败就在附近换几个；
// 都没成就退回"让系统分配 + 重试"：Windows 上 bind 127.0.0.1:0 有一定概率
// 直接返回 WSAEACCES(10013) —— 动态端口段里夹着成片的保留区间，
// 内核偶尔会把保留段里的端口分配出来。那不是绑定写错了，换端口重试就能过去。
func listenLoopback() (net.Listener, error) {
	if port := preferredPort(); port != 0 {
		for offset := 0; offset <= 16; offset++ {
			for _, candidate := range [2]int{port + offset, port - offset} {
				if candidate <= 1024 || candidate > 65535 {
					continue
				}
				if listener, err := net.Listen("tcp4", fmt.Sprintf("127.0.0.1:%d", candidate)); err == nil {
					return listener, nil
				}
			}
		}
	}
	// 自己挑一个显式端口：系统分配（端口 0）在爆发期会连着被拒 ——
	// 实测同一时刻 bind(0) 失败 67/200，而 32000-34999 的显式端口 0/200 失败。
	for attempt := 0; attempt < 32; attempt++ {
		port := 24000 + mathrand.Intn(16000)
		if listener, err := net.Listen("tcp4", fmt.Sprintf("127.0.0.1:%d", port)); err == nil {
			return listener, nil
		}
	}
	var err error
	for attempt := 0; attempt < 100; attempt++ {
		var listener net.Listener
		listener, err = net.Listen("tcp4", "127.0.0.1:0")
		if err == nil {
			return listener, nil
		}
		if !isPortDenied(err) {
			return nil, err
		}
		time.Sleep(5 * time.Millisecond)
	}
	return nil, fmt.Errorf("%w（本机动态端口段被 Hyper-V/WinNAT 保留，绑定反复被拒）", err)
}

// preferredPort 取出 app 指定的端口；没有或非法就返回 0。
func preferredPort() int {
	value := os.Getenv(envLoopbackPort)
	if value == "" {
		return 0
	}
	port, err := strconv.Atoi(value)
	if err != nil || port <= 1024 || port > 65535 {
		return 0
	}
	return port
}

// isPortDenied 判断错误是不是"端口被系统拒绝"这一类（值得换个端口重试的）。
func isPortDenied(err error) bool {
	var errno syscall.Errno
	if errors.As(err, &errno) && uintptr(errno) == wsaEACCES {
		return true
	}
	msg := strings.ToLower(err.Error())
	return strings.Contains(msg, "forbidden by its access permissions") ||
		strings.Contains(msg, "access permissions")
}
