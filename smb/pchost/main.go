// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

package main

import (
	"bufio"
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"log"
	"math/rand"
	"net"
	"os"
	"path/filepath"
	"strconv"
	"strings"
	"syscall"
	"time"

	"github.com/sonroyaalmerol/go-smb-server/smb/auth"
	"github.com/sonroyaalmerol/go-smb-server/smb/ntlmssp"
	"github.com/sonroyaalmerol/go-smb-server/smb/server"
	"github.com/sonroyaalmerol/go-smb-server/smb/vfs"
)

type config struct {
	Password      string
	Username      string
	AuthMode      string
	Nodes         map[string]string
	ReadOnly      bool
	SMB21ReadOnly bool
}

func run() error {
	input := bufio.NewReaderSize(os.Stdin, 1<<20)
	line, err := input.ReadSlice('\n')
	if err != nil {
		return err
	}
	var cfg config
	if json.Unmarshal(line, &cfg) != nil || len(cfg.Nodes) == 0 {
		return errors.New("invalid SMB share configuration")
	}
	shares := make([]vfs.Share, 0, len(cfg.Nodes))
	var legacyShares []vfs.Share
	names := map[string]bool{"IPC$": true}
	for name, directory := range cfg.Nodes {
		upper := strings.ToUpper(name)
		if names[upper] || strings.HasSuffix(name, "$") || strings.ContainsAny(name, `"/\[]:|<>+=;,?*`) || name == "" {
			return fmt.Errorf("invalid or duplicate SMB share name %q", name)
		}
		names[upper] = true
		volume := filepath.VolumeName(directory)
		if !filepath.IsAbs(directory) || len(volume) != 2 || volume[1] != ':' {
			return fmt.Errorf("share %q requires a local directory", name)
		}
		var backend vfs.Backend
		if cfg.ReadOnly {
			ro, err := vfs.NewReadOnlyBackend(directory)
			if err != nil {
				return err
			}
			defer ro.Close()
			backend = ro
		} else {
			rw, err := vfs.NewConfinedBackend(directory)
			if err != nil {
				return err
			}
			defer rw.Close()
			rw.AllowNamespaceWrites = true
			if cfg.SMB21ReadOnly {
				ro, err := vfs.NewReadOnlyBackend(directory)
				if err != nil {
					return err
				}
				defer ro.Close()
				legacyShares = append(legacyShares, vfs.NewDiskShare(name, ro))
			}
			backend = rw
		}
		shares = append(shares, vfs.NewDiskShare(name, backend))
	}
	var factory auth.Factory
	switch cfg.AuthMode {
	case "windows":
		factory, err = ntlmssp.NewWindowsServer()
		if err != nil {
			return err
		}
	case "", "fixed", "random":
		if cfg.Username == "" {
			cfg.Username = "rs4a"
		}
		if cfg.Password == "" {
			return errors.New("missing SMB password")
		}
		factory = ntlmssp.NewServer(shareCredentials{cfg.Username, cfg.Password}, "RS4A")
	default:
		return errors.New("unknown SMB authentication mode")
	}
	options := []server.Option{server.WithShares(shares...), server.WithAuth(factory), server.WithoutOplocks()}
	if !cfg.ReadOnly {
		options = append(options, server.WithEncryptionRequired(), server.WithSMB21ReadOnlyShares(legacyShares...))
	}
	srv, err := server.New(options...)
	if err != nil {
		return err
	}
	ln, err := listenLoopback()
	if err != nil {
		return err
	}
	ctx, cancel := context.WithCancel(context.Background())
	defer cancel()
	go func() { io.Copy(io.Discard, input); cancel() }()
	fmt.Printf("READY %d\n", ln.Addr().(*net.TCPAddr).Port)
	return srv.Serve(ctx, ln)
}
func main() {
	if err := run(); err != nil {
		log.Fatal(err)
	}
}

// wsaEACCES 是 Windows 上 bind/connect 被系统拒绝时的错误码（10013）。
const wsaEACCES = 10013

// envLoopbackPort 是 app 递进来的端口：它先读 `netsh ... excludedportrange`，
// 避开系统保留段再选一个真能绑上的端口。有了它就不用去碰系统的动态分配。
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
		port := 24000 + rand.Intn(16000)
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

type shareCredentials struct{ username, password string }

func (c shareCredentials) LookupNTOWFv2(_ context.Context, domain, user string) ([]byte, error) {
	if !strings.EqualFold(c.username, user) {
		return nil, ntlmssp.ErrUnknownUser
	}
	return ntlmssp.NTOWFv2(c.password, user, domain), nil
}
