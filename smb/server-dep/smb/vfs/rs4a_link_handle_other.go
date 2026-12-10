//go:build !linux && !android

package vfs

import (
	"context"
	"errors"
)

func (b *ConfinedBackend) newLinkHandle(_ string, info FileInfo, _ OpenOptions) Handle {
	return &reparseHandle{info: info}
}

func (h *confinedHandle) SetReparsePoint(context.Context, ReparsePoint) error {
	return errors.ErrUnsupported
}
