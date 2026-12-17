// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

package main

import (
	"errors"
	"flag"
	"fmt"
	"io"
	"log"
	"net"
	"os"
	"syscall"
	"time"
)

func main() {
	port := flag.Int("port", 1445, "preferred loopback port")
	upstream := flag.String("upstream", "", "ADB reverse abstract socket name")
	flag.Parse()
	if *upstream == "" {
		log.Fatal("missing upstream socket name")
	}
	address := &net.TCPAddr{IP: net.IPv4(127, 0, 0, 1), Port: *port}
	listener, err := net.ListenTCP("tcp4", address)
	if errors.Is(err, syscall.EADDRINUSE) {
		address.Port = 0
		listener, err = net.ListenTCP("tcp4", address)
	}
	if err != nil {
		log.Fatal(err)
	}
	defer listener.Close()
	go func() {
		// The host keeps the adb shell's stdin open for the lifetime of the relay.
		_, _ = io.Copy(io.Discard, os.Stdin)
		os.Exit(0)
	}()
	fmt.Printf("PORT %d\n", listener.Addr().(*net.TCPAddr).Port)
	for {
		client, err := listener.AcceptTCP()
		if err != nil {
			log.Fatal(err)
		}
		go relay(client, *upstream)
	}
}

func relay(client *net.TCPConn, abstractName string) {
	defer client.Close()
	conn, err := net.DialTimeout("unix", "@"+abstractName, 5*time.Second)
	if err != nil {
		return
	}
	server := conn.(*net.UnixConn)
	defer server.Close()

	done := make(chan struct{})
	go func() {
		defer close(done)
		_, _ = io.Copy(server, client)
		_ = server.CloseWrite()
	}()
	_, _ = io.Copy(client, server)
	_ = client.CloseWrite()
	// A server-side close must release a client that is waiting before its next write.
	_ = client.SetReadDeadline(time.Now())
	<-done
}
