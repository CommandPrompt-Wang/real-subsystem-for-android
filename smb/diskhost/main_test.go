// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

//go:build windows

package main

import (
	"encoding/json"
	"errors"
	"io/fs"
	"net/http/httptest"
	"net/url"
	"os"
	"path/filepath"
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
