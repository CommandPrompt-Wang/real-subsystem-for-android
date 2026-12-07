package main

import (
	"bufio"
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"log"
	"net"
	"os"
	"path/filepath"
	"strings"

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
	ln, err := net.Listen("tcp4", "127.0.0.1:0")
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

type shareCredentials struct{ username, password string }

func (c shareCredentials) LookupNTOWFv2(_ context.Context, domain, user string) ([]byte, error) {
	if !strings.EqualFold(c.username, user) {
		return nil, ntlmssp.ErrUnknownUser
	}
	return ntlmssp.NTOWFv2(c.password, user, domain), nil
}
