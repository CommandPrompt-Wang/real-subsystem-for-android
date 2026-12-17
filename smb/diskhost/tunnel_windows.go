// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

package main

import (
	"context"
	"errors"
	"fmt"
	"log"
	"os/exec"
	"strconv"
	"strings"
	"syscall"
	"time"
)

// Each caller reserves a fresh abstract socket name for its session. A failed
// --no-rebind must leave the pre-existing mapping alone.
func openTunnel(adb, serial, name string, port int) (func(), error) {
	if adb == "" || serial == "" || !strings.HasPrefix(name, "rs4a-disk-") || strings.ContainsAny(name, ":/\\ \r\n\t") {
		return nil, errors.New("invalid session tunnel arguments")
	}
	socket := "localabstract:" + name
	target := "tcp:" + strconv.Itoa(port)
	reverse := func(limit time.Duration, args ...string) (string, error) {
		ctx, cancel := context.WithTimeout(context.Background(), limit)
		defer cancel()
		cmd := exec.CommandContext(ctx, adb, append([]string{"-s", serial, "reverse"}, args...)...)
		cmd.SysProcAttr = &syscall.SysProcAttr{HideWindow: true}
		cmd.WaitDelay = 250 * time.Millisecond
		out, err := cmd.CombinedOutput()
		if ctx.Err() != nil {
			return string(out), ctx.Err()
		}
		return string(out), err
	}
	remove := func() {
		if out, err := reverse(2500*time.Millisecond, "--remove", socket); err != nil {
			log.Printf("remove ADB reverse: %v %s", err, strings.TrimSpace(out))
		}
	}
	out, err := reverse(8*time.Second, "--no-rebind", socket, target)
	if err != nil {
		// On timeout the server might already have installed our mapping.
		if errors.Is(err, context.DeadlineExceeded) {
			if list, listErr := reverse(1500*time.Millisecond, "--list"); listErr == nil {
				for _, line := range strings.Split(list, "\n") {
					fields := strings.Fields(line)
					if len(fields) == 3 && fields[1] == socket && fields[2] == target {
						remove()
						break
					}
				}
			}
		}
		return nil, fmt.Errorf("create ADB reverse: %w %s", err, strings.TrimSpace(out))
	}
	return remove, nil
}
