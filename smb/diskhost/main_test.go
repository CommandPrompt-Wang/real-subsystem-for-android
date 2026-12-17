// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

//go:build windows

package main

import (
	"crypto/sha256"
	"encoding/hex"
	"encoding/json"
	"errors"
	"io/fs"
	"net/http/httptest"
	"net/url"
	"os"
	"path/filepath"
	"strconv"
	"strings"
	"testing"
)

func TestExport(t *testing.T) {
	parent := t.TempDir()
	rootPath := filepath.Join(parent, "selected")
	nested := filepath.Join(rootPath, "资料")
	if err := os.MkdirAll(nested, 0700); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(filepath.Join(nested, "hello.txt"), []byte("hello"), 0600); err != nil {
		t.Fatal(err)
	}
	root, err := os.OpenRoot(rootPath)
	if err != nil {
		t.Fatal(err)
	}
	defer root.Close()
	otherPath := t.TempDir()
	if err := os.WriteFile(filepath.Join(otherPath, "other.txt"), []byte("second root"), 0600); err != nil {
		t.Fatal(err)
	}
	other, err := os.OpenRoot(otherPath)
	if err != nil {
		t.Fatal(err)
	}
	defer other.Close()
	e := export{roots: map[string]*os.Root{"d": root, "资料": other}, token: "abc"}
	defer e.closeHandles()
	get := func(route, p string, auth bool) (int, string) {
		r := httptest.NewRequest("GET", route+"?path="+url.QueryEscape(p)+"&offset=2&length=6", nil)
		if auth {
			r.Header.Set("Authorization", "Bearer abc")
		}
		w := httptest.NewRecorder()
		e.ServeHTTP(w, r)
		return w.Code, w.Body.String()
	}
	request := func(method, endpoint string) *httptest.ResponseRecorder {
		r := httptest.NewRequest(method, endpoint, nil)
		r.Header.Set("Authorization", "Bearer abc")
		w := httptest.NewRecorder()
		e.ServeHTTP(w, r)
		return w
	}
	if code, body := get("/list", "", true); code != 200 || !strings.Contains(body, "资料") || !strings.Contains(body, `"d"`) {
		t.Fatalf("root list %d %q", code, body)
	}
	if code, _ := get("/stat", "资料/other.txt", true); code != 200 {
		t.Fatalf("second root stat: %d", code)
	}
	if code, _ := get("/stat", "d/other.txt", true); code != 404 {
		t.Fatalf("node isolation: %d", code)
	}
	opened := request("POST", "/open?path="+url.QueryEscape("d/资料/hello.txt"))
	var id string
	if opened.Code != 200 || json.Unmarshal(opened.Body.Bytes(), &id) != nil || id == "" {
		t.Fatal(opened.Body.String())
	}
	original := filepath.Join(nested, "hello.txt")
	old := filepath.Join(nested, "previous.txt")
	renameErr := os.Rename(original, old)
	if renameErr == nil {
		if err := os.WriteFile(original, []byte("replaced"), 0600); err != nil {
			t.Fatal(err)
		}
	}
	endpoint := "/read?handle=" + id + "&offset=2&length=6"
	if w := request("GET", endpoint); w.Code != 200 || w.Body.String() != "llo" {
		t.Fatalf("read %d %q", w.Code, w.Body.String())
	}
	if w := request("POST", "/close?handle="+id); w.Code != 200 {
		t.Fatal(w.Code)
	}
	if w := request("GET", endpoint); w.Code != 404 {
		t.Fatal(w.Code)
	}
	if renameErr != nil {
		if err := os.Rename(original, old); err != nil {
			t.Fatal(err)
		}
		if err := os.Rename(old, original); err != nil {
			t.Fatal(err)
		}
	}
	if status, body := get("/list", "d/资料", true); status != 200 || !strings.Contains(body, "hello.txt") {
		t.Fatalf("list %d %q", status, body)
	}
	if status, _ := get("/list", "", false); status != 401 {
		t.Fatal(status)
	}
	for _, p := range []string{"d/../outside", "d/资料/hello.txt:secret", "d/CON", "d/a\\b", "d//x", "d/资料./hello.txt"} {
		if status, _ := get("/stat", p, true); status != 403 {
			t.Errorf("%q: %d", p, status)
		}
	}
	if status, _ := get("/stat", "d/missing", true); status != 404 {
		t.Fatal(status)
	}
	t.Run("directory link", func(t *testing.T) {
		if err := os.Symlink(parent, filepath.Join(rootPath, "link")); err != nil {
			t.Skip(err)
		}
		_, err := e.open("d/link")
		if !errors.Is(err, fs.ErrPermission) {
			t.Fatal(err)
		}
	})
}

func TestCopyRange(t *testing.T) {
	dir := t.TempDir()
	write := func(name, content string) {
		if err := os.WriteFile(filepath.Join(dir, name), []byte(content), 0600); err != nil {
			t.Fatal(err)
		}
	}
	write("src", "source-payload")
	write("dst", "old")
	write("other", "untouched")
	root, err := os.OpenRoot(dir)
	if err != nil {
		t.Fatal(err)
	}
	defer root.Close()
	e := export{roots: map[string]*os.Root{"d": root}, token: "abc", writable: true}
	defer e.closeHandles()
	open := func(name string, flags int) string {
		f, err := root.OpenFile(name, flags, 0)
		if err != nil {
			t.Fatal(err)
		}
		id := name
		if e.handles == nil {
			e.handles = map[string]*os.File{}
		}
		e.handles[id] = f
		return id
	}
	src := open("src", os.O_RDONLY)
	dst := open("dst", os.O_RDWR)
	other := open("other", os.O_RDWR)
	copyRange := func(dstID string, content []byte) int {
		sum := sha256.Sum256(content)
		endpoint := "/copyrange?src=" + url.QueryEscape(src) + "&srcOffset=0&dst=" + url.QueryEscape(dstID) +
			"&dstOffset=0&length=" + strconv.Itoa(len(content)) + "&sha256=" + hex.EncodeToString(sum[:])
		r := httptest.NewRequest("POST", endpoint, nil)
		r.Header.Set("Authorization", "Bearer abc")
		w := httptest.NewRecorder()
		e.ServeHTTP(w, r)
		return w.Code
	}
	payload := []byte("source-payload")
	if code := copyRange(dst, payload); code != 200 {
		t.Fatalf("copy range status %d", code)
	}
	if got, err := os.ReadFile(filepath.Join(dir, "dst")); err != nil || string(got) != string(payload) {
		t.Fatalf("copied content %q, %v", got, err)
	}
	write("src", "source-changed")
	if code := copyRange(other, payload); code != 409 {
		t.Fatalf("stale source status %d", code)
	}
	if got, err := os.ReadFile(filepath.Join(dir, "other")); err != nil || string(got) != "untouched" {
		t.Fatalf("mismatched copy changed destination: %q, %v", got, err)
	}
}
