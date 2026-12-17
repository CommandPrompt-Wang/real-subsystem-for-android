// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

package main

import (
	"bytes"
	"encoding/binary"
	"flag"
	"fmt"
	"io"
	"log"
	"net"
	"os"
	"sync/atomic"
	"time"

	"github.com/sonroyaalmerol/go-smb-server/smb/wire"
)

func trace(direction string, body []byte) {
	for len(body) >= 64 && string(body[:4]) == "\xfeSMB" {
		cmd := binary.LittleEndian.Uint16(body[12:14])
		id := binary.LittleEndian.Uint64(body[24:32])
		next := int(binary.LittleEndian.Uint32(body[20:24]))
		part := body
		if next != 0 {
			if next < 64 || next > len(body) {
				log.Printf("%s invalid compound offset=%d", direction, next)
				return
			}
			part = body[:next]
		}
		extra := ""
		if direction == "request" {
			switch {
			case cmd == 5 && len(part) >= 120:
				off := int(binary.LittleEndian.Uint16(part[108:110]))
				n := int(binary.LittleEndian.Uint16(part[110:112]))
				if off >= 0 && n >= 0 && off+n <= len(part) {
					extra = fmt.Sprintf(" name=%q", wire.UTF16FromBytes(part[off:off+n]))
				}
			case (cmd == 14 || cmd == 16 || cmd == 17) && len(part) >= 68:
				extra = fmt.Sprintf(" class=%02x,%02x", part[66], part[67])
				if cmd == 14 && len(part) >= 96 {
					extra += fmt.Sprintf(" buffer=%d", binary.LittleEndian.Uint32(part[92:96]))
				}
				if cmd == 17 && len(part) >= 96 {
					n := int(binary.LittleEndian.Uint32(part[68:72]))
					off := int(binary.LittleEndian.Uint16(part[72:74]))
					if n == 8 && off >= 0 && off+n <= len(part) {
						extra += fmt.Sprintf(" value=%d", binary.LittleEndian.Uint64(part[off:off+n]))
					}
				}
			}
		} else {
			extra = fmt.Sprintf(" status=%08x", binary.LittleEndian.Uint32(part[8:12]))
			if cmd == 16 && len(part) >= 72 && binary.LittleEndian.Uint32(part[8:12]) == 0 {
				off := int(binary.LittleEndian.Uint16(part[66:68]))
				n := int(binary.LittleEndian.Uint32(part[68:72]))
				if off >= 0 && n >= 0 && off+n <= len(part) {
					extra += fmt.Sprintf(" info=%x", part[off:off+n])
				}
			}
		}
		log.Printf("%s id=%d cmd=%d flags=%08x length=%d%s", direction, id, cmd, binary.LittleEndian.Uint32(part[16:20]), len(part), extra)
		if next == 0 {
			break
		}
		body = body[next:]
	}
}

func transfer(dst net.Conn, src net.Conn, direction string, directNTLM *atomic.Bool, quiet bool, traffic *atomic.Uint64) {
	defer dst.Close()
	defer src.Close()
	header := make([]byte, 4)
	for {
		if _, err := io.ReadFull(src, header); err != nil {
			return
		}
		size := int(header[1])<<16 | int(header[2])<<8 | int(header[3])
		if size > 16*1024*1024 {
			log.Printf("%s oversized frame: %d", direction, size)
			return
		}
		body := make([]byte, size)
		if _, err := io.ReadFull(src, body); err != nil {
			return
		}
		if direction == "request" && len(body) >= 5 && string(body[:4]) == "\xffSMB" && body[4] == 0x72 {
			if !bytes.Contains(body, []byte("SMB 2.???\x00")) {
				log.Print("SMB1 negotiate did not offer SMB 2.???")
				return
			}
			responseHeader := wire.Header{StructureSize: 64, Credit: 1, Flags: wire.FlagServerToRedir}
			response := responseHeader.Append(nil)
			responseBody := wire.NegotiateResponse{
				SecurityMode: wire.SigningEnabled, DialectRevision: 0x02ff,
				MaxTransactSize: 65536, MaxReadSize: 65536, MaxWriteSize: 65536,
			}
			response = responseBody.Append(response)
			packet := []byte{0, byte(len(response) >> 16), byte(len(response) >> 8), byte(len(response))}
			if _, err := src.Write(append(packet, response...)); err != nil {
				return
			}
			fmt.Println("replied to SMB1 multi-protocol negotiate with SMB2 wildcard")
			continue
		}
		if len(body) >= 64 && string(body[:4]) == "\xfeSMB" {
			if !quiet {
				trace(direction, body)
			}
			if binary.LittleEndian.Uint16(body[12:14]) == 1 {
				offsetField := 68
				if direction == "request" {
					offsetField = 76
				}
				if len(body) >= offsetField+4 {
					offset := int(binary.LittleEndian.Uint16(body[offsetField:]))
					length := int(binary.LittleEndian.Uint16(body[offsetField+2:]))
					if offset >= 0 && length > 0 && offset+length <= len(body) {
						token := body[offset : offset+length]
						raw := bytes.HasPrefix(token, []byte("NTLMSSP\x00"))
						if direction == "request" && binary.LittleEndian.Uint64(body[40:48]) == 0 {
							directNTLM.Store(raw)
						}
					}
				}
			}
		} else {
			prefix := body
			if len(prefix) > 4 {
				prefix = prefix[:4]
			}
			fmt.Printf("%s frame size=%d prefix=%x\n", direction, size, prefix)
		}
		written, err := dst.Write(append(header, body...))
		traffic.Add(uint64(written))
		if err != nil {
			return
		}
	}
}

func publishTraffic(path string, traffic *atomic.Uint64) {
	ticker := time.NewTicker(250 * time.Millisecond)
	defer ticker.Stop()
	var previous uint64
	first := true
	for range ticker.C {
		current := traffic.Load()
		if !first && current == previous {
			continue
		}
		// The app may be reading the previous sample. Retry at the next tick if writing fails.
		if os.WriteFile(path, []byte(fmt.Sprintf("%d\n", current)), 0o600) == nil {
			previous = current
			first = false
		}
	}
}

func main() {
	listen := flag.String("listen", "127.0.0.1:14645", "listen address")
	upstream := flag.String("upstream", "127.0.0.1:54657", "ADB forward address")
	quiet := flag.Bool("quiet", false, "do not log file names or SMB metadata")
	trafficFile := flag.String("traffic-file", "", "write cumulative forwarded bytes for the desktop monitor")
	flag.Parse()
	listener, err := net.Listen("tcp", *listen)
	if err != nil {
		log.Fatal(err)
	}
	defer listener.Close()
	var traffic atomic.Uint64
	if *trafficFile != "" {
		go publishTraffic(*trafficFile, &traffic)
	}
	fmt.Println("probe proxy listening")
	for {
		client, err := listener.Accept()
		if err != nil {
			log.Fatal(err)
		}
		fmt.Println("client connected")
		server, err := net.Dial("tcp", *upstream)
		if err != nil {
			client.Close()
			log.Print(err)
			continue
		}
		directNTLM := &atomic.Bool{}
		go transfer(server, client, "request", directNTLM, *quiet, &traffic)
		go transfer(client, server, "response", directNTLM, *quiet, &traffic)
	}
}
