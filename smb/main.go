// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

package main

import (
	"context"
	"encoding/base64"
	"flag"
	"log"
	"log/slog"
	"os"
	"os/signal"
	"syscall"
	"time"
	"unicode/utf8"

	"github.com/sonroyaalmerol/go-smb-server/smb/ntlmssp"
	"github.com/sonroyaalmerol/go-smb-server/smb/server"
	"github.com/sonroyaalmerol/go-smb-server/smb/vfs"
)

func main() {
	addr := flag.String("addr", "127.0.0.1:4450", "SMB listen address")
	root := flag.String("root", "/data/local/tmp/rs4a-smb-probe-34b1c3a6", "isolated share root")
	encodedRoot := flag.String("root-base64", "", "export path as base64-encoded UTF-8")
	encodedShareName := flag.String("share-name-base64", "", "SMB share name as base64-encoded UTF-8")
	readOnly := flag.Bool("read-only", false, "share files read-only")
	requireEncryption := flag.Bool("require-encryption", true, "require SMB 3 encryption; required for writes")
	confinedWrite := flag.Bool("confined-write", false, "explicitly select confined writes, as required by namespace-write")
	namespaceWrite := flag.Bool("namespace-write", false, "allow file rename and file or empty-directory deletion in an isolated export")
	leaseFile := flag.String("lease-file", "", "stop if the desktop mount lease expires")
	debug := flag.Bool("debug", false, "log protocol command status")
	flag.Parse()
	shareName := "probe"
	if *encodedShareName != "" {
		shareName = decodeName(*encodedShareName, "SMB share name")
	}
	if *encodedRoot != "" {
		*root = decodeName(*encodedRoot, "export path")
	}
	if *confinedWrite && *readOnly {
		log.Fatal("confined-write cannot be combined with read-only")
	}
	if !*readOnly && !*requireEncryption {
		log.Fatal("the writable share requires SMB encryption")
	}
	if *namespaceWrite && !*confinedWrite {
		log.Fatal("namespace-write requires confined-write")
	}
	password := os.Getenv("RS4A_PROBE_PASSWORD")
	if password == "" {
		log.Fatal("missing probe password")
	}
	var backend vfs.Backend
	if *readOnly {
		ro, err := vfs.NewReadOnlyBackend(*root)
		if err != nil {
			log.Fatal(err)
		}
		defer ro.Close()
		backend = ro
	} else {
		confined, err := vfs.NewConfinedBackend(*root)
		if err != nil {
			log.Fatal(err)
		}
		defer confined.Close()
		confined.AllowNamespaceWrites = *namespaceWrite
		backend = confined
	}
	credentials := ntlmssp.NewMemoryCredentials()
	credentials.Add("WORKGROUP", "rs4aprobe", password)
	options := []server.Option{
		server.WithAddr(*addr),
		server.WithShares(vfs.NewDiskShare(shareName, backend)),
		server.WithAuth(ntlmssp.NewServer(credentials, "RS4APROBE")),
	}
	if *requireEncryption {
		options = append(options, server.WithEncryptionRequired())
	}
	if !*readOnly {
		options = append(options, server.WithSingleConnection(), server.WithoutOplocks())
	}
	if *debug {
		options = append(options, server.WithLogger(slog.New(slog.NewTextHandler(os.Stderr, &slog.HandlerOptions{Level: slog.LevelDebug}))))
	}
	srv, err := server.New(options...)
	if err != nil {
		log.Fatal(err)
	}
	ctx, stop := signal.NotifyContext(context.Background(), syscall.SIGINT, syscall.SIGTERM)
	defer stop()
	if *leaseFile != "" {
		go watchMountLease(ctx, stop, *leaseFile)
	}
	if err := srv.ListenAndServe(ctx); err != nil {
		log.Fatal(err)
	}
}

func decodeName(value, description string) string {
	decoded, err := base64.StdEncoding.DecodeString(value)
	if err != nil || len(decoded) == 0 || !utf8.Valid(decoded) {
		log.Fatalf("invalid encoded %s", description)
	}
	return string(decoded)
}

func watchMountLease(ctx context.Context, stop context.CancelFunc, path string) {
	ticker := time.NewTicker(2 * time.Second)
	defer ticker.Stop()
	for {
		select {
		case <-ctx.Done():
			return
		case <-ticker.C:
			info, err := os.Stat(path)
			if err != nil || time.Since(info.ModTime()) > 45*time.Second {
				stop()
				return
			}
		}
	}
}
