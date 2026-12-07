package vfs

import (
	"context"
	"fmt"
	"syscall"
)

func (b *LocalBackend) FilesystemSpace(_ context.Context) (FilesystemSpace, error) {
	return filesystemSpace(b.Root)
}

func (b *ReadOnlyBackend) FilesystemSpace(_ context.Context) (FilesystemSpace, error) {
	return filesystemSpace(b.path)
}

func (b *ConfinedBackend) FilesystemSpace(_ context.Context) (FilesystemSpace, error) {
	return filesystemSpace(b.path)
}

func filesystemSpace(path string) (FilesystemSpace, error) {
	var stat syscall.Statfs_t
	if err := syscall.Statfs(path, &stat); err != nil {
		return FilesystemSpace{}, err
	}
	if stat.Bsize <= 0 || uint64(stat.Bsize) > uint64(^uint32(0)) {
		return FilesystemSpace{}, fmt.Errorf("invalid filesystem block size %d", stat.Bsize)
	}
	return FilesystemSpace{
		TotalBlocks:     stat.Blocks,
		AvailableBlocks: stat.Bavail,
		FreeBlocks:      stat.Bfree,
		BlockSize:       uint32(stat.Bsize),
	}, nil
}
