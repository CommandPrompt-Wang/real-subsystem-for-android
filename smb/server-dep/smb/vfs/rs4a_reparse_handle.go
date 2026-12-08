package vfs

import (
	"context"
	"errors"
	"io/fs"
	"iter"
)

type reparseHandle struct {
	info FileInfo
}

func (h *reparseHandle) Read(context.Context, int64, []byte) (int, error) {
	return 0, errors.ErrUnsupported
}

func (h *reparseHandle) Write(context.Context, int64, []byte) (int, error) {
	return 0, fs.ErrPermission
}

func (h *reparseHandle) Close(context.Context) error { return nil }

func (h *reparseHandle) Stat(context.Context) (FileInfo, error) { return h.info, nil }

func (h *reparseHandle) Enumerate(context.Context, string) iter.Seq2[FileInfo, error] {
	return func(yield func(FileInfo, error) bool) {
		yield(FileInfo{}, errors.ErrUnsupported)
	}
}

func (h *reparseHandle) GetReparsePoint() (ReparsePoint, bool) {
	return h.info.ReparsePoint, h.info.IsReparsePoint
}
