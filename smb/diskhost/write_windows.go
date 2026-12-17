// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

package main

import (
	"crypto/sha256"
	"crypto/subtle"
	"encoding/hex"
	"errors"
	"io"
	"io/fs"
	"net/http"
	"os"
	"strconv"
	"strings"
)

var errCrossNode = errors.New("rename crosses export nodes")

func mutation(op string) bool {
	switch op {
	case "/create", "/mkdir", "/unlink", "/rmdir", "/rename", "/write", "/sync", "/truncate", "/resize", "/copyrange":
		return true
	}
	return false
}

func (e *export) copyRange(w http.ResponseWriter, r *http.Request) {
	q := r.URL.Query()
	srcOffset, offsetErr := strconv.ParseInt(q.Get("srcOffset"), 10, 64)
	dstOffset, dstErr := strconv.ParseInt(q.Get("dstOffset"), 10, 64)
	length, lengthErr := strconv.ParseInt(q.Get("length"), 10, 64)
	if offsetErr != nil || dstErr != nil || lengthErr != nil || srcOffset < 0 || dstOffset < 0 || length <= 0 || length > 4<<20 {
		fail(w, fs.ErrInvalid)
		return
	}
	e.mu.Lock()
	src := e.handles[q.Get("src")]
	dst := e.handles[q.Get("dst")]
	e.mu.Unlock()
	if src == nil || dst == nil {
		fail(w, fs.ErrNotExist)
		return
	}
	buf := make([]byte, int(length))
	n, err := src.ReadAt(buf, srcOffset)
	if err != nil && !errors.Is(err, io.EOF) {
		fail(w, err)
		return
	}
	if n != len(buf) {
		http.Error(w, "source changed", http.StatusConflict)
		return
	}
	if expected := q.Get("sha256"); expected != "" {
		sum := sha256.Sum256(buf)
		if subtle.ConstantTimeCompare([]byte(hex.EncodeToString(sum[:])), []byte(expected)) != 1 {
			http.Error(w, "source changed", http.StatusConflict)
			return
		}
	}
	written, err := dst.WriteAt(buf, dstOffset)
	if err != nil || written != len(buf) {
		fail(w, err)
		return
	}
	reply(w, written)
}

func changeHandle(w http.ResponseWriter, r *http.Request, file *os.File) {
	var err error
	switch r.URL.Path {
	case "/sync":
		err = file.Sync()
	case "/truncate", "/resize":
		size, parseErr := strconv.ParseInt(r.URL.Query().Get("size"), 10, 64)
		if parseErr != nil || size < 0 {
			fail(w, fs.ErrInvalid)
			return
		}
		err = file.Truncate(size)
	case "/write":
		offset, parseErr := strconv.ParseInt(r.URL.Query().Get("offset"), 10, 64)
		if parseErr != nil || offset < 0 {
			fail(w, fs.ErrInvalid)
			return
		}
		data, readErr := io.ReadAll(http.MaxBytesReader(w, r.Body, 1<<20))
		if readErr != nil {
			fail(w, fs.ErrInvalid)
			return
		}
		var count int
		count, err = file.WriteAt(data, offset)
		if count > 0 || err == nil {
			reply(w, count)
			return
		}
	}
	if err != nil {
		fail(w, err)
	}
}

func (e *export) changePath(w http.ResponseWriter, r *http.Request, p string) {
	parts := strings.Split(p, "/")
	if len(parts) < 2 || !allowedName(parts[len(parts)-1]) {
		fail(w, fs.ErrPermission)
		return
	}
	parent, err := e.open(strings.Join(parts[:len(parts)-1], "/"))
	if err != nil {
		fail(w, err)
		return
	}
	defer parent.Close()
	root, err := openPinnedRoot(e.roots[parts[0]], parent, strings.Join(parts[1:len(parts)-1], "/"))
	if err != nil {
		fail(w, err)
		return
	}
	defer root.Close()
	name := parts[len(parts)-1]
	before, err := root.Lstat(name)
	exists := err == nil
	if exists && !allowedFile(before) {
		fail(w, fs.ErrPermission)
		return
	}
	if !exists && !errors.Is(err, fs.ErrNotExist) {
		fail(w, err)
		return
	}
	switch r.URL.Path {
	case "/mkdir":
		err = root.Mkdir(name, 0777)
	case "/unlink", "/rmdir":
		if exists && before.IsDir() != (r.URL.Path == "/rmdir") {
			err = fs.ErrInvalid
		} else if exists {
			err = root.Remove(name)
		}
	case "/rename":
		if exists {
			err = e.rename(p, r.URL.Query().Get("to"))
		}
	case "/open", "/create", "/resize":
		access := r.URL.Query().Get("access")
		flags := os.O_RDONLY
		switch access {
		case "1":
			flags = os.O_WRONLY
		case "2":
			flags = os.O_RDWR
		case "", "0":
		default:
			fail(w, fs.ErrInvalid)
			return
		}
		if r.URL.Path == "/resize" {
			flags = os.O_WRONLY
		}
		if !e.writable && flags != os.O_RDONLY {
			fail(w, fs.ErrPermission)
			return
		}
		if r.URL.Path == "/create" && !exists {
			flags |= os.O_CREATE | os.O_EXCL
		} else if !exists {
			fail(w, fs.ErrNotExist)
			return
		} else if r.URL.Path == "/create" && r.URL.Query().Get("exclusive") == "1" {
			fail(w, fs.ErrExist)
			return
		}
		file, openErr := root.OpenFile(name, flags, 0666)
		if openErr != nil {
			fail(w, openErr)
			return
		}
		st, statErr := file.Stat()
		if statErr != nil || !allowedFile(st) || !st.Mode().IsRegular() || exists && !os.SameFile(before, st) {
			file.Close()
			fail(w, fs.ErrPermission)
			return
		}
		if r.URL.Path == "/resize" {
			defer file.Close()
			changeHandle(w, r, file)
			return
		}
		if r.URL.Query().Get("truncate") == "1" {
			if !e.writable || flags&3 == os.O_RDONLY {
				file.Close()
				fail(w, fs.ErrPermission)
				return
			}
			if err := file.Truncate(0); err != nil {
				file.Close()
				fail(w, err)
				return
			}
		}
		e.keep(w, file)
		return
	}
	if err != nil {
		fail(w, err)
	}
}

func openPinnedRoot(base *os.Root, dir *os.File, relative string) (*os.Root, error) {
	if relative == "" {
		relative = "."
	}
	root, err := base.OpenRoot(relative)
	if err != nil {
		return nil, err
	}
	expected, a := dir.Stat()
	actual, b := root.Stat(".")
	if a != nil || b != nil || !os.SameFile(expected, actual) {
		root.Close()
		return nil, fs.ErrPermission
	}
	return root, nil
}

func (e *export) rename(from, to string) error {
	src := strings.Split(from, "/")
	dst := strings.Split(to, "/")
	if src[0] != dst[0] {
		return errCrossNode
	}
	if len(dst) < 2 || !allowedName(dst[len(dst)-1]) {
		return fs.ErrPermission
	}
	dir, err := e.open(strings.Join(dst[:len(dst)-1], "/"))
	if err != nil {
		return err
	}
	defer dir.Close()
	root := e.roots[src[0]]
	target := strings.Join(dst[1:], "/")
	st, err := root.Lstat(target)
	if err == nil && !allowedFile(st) {
		return fs.ErrPermission
	}
	if err != nil && !errors.Is(err, fs.ErrNotExist) {
		return err
	}
	return root.Rename(strings.Join(src[1:], "/"), target)
}
