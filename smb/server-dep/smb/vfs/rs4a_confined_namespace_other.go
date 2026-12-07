//go:build !linux && !android && !windows

package vfs

import "errors"

func (h *confinedHandle) removeEntry() error { return errors.ErrUnsupported }

