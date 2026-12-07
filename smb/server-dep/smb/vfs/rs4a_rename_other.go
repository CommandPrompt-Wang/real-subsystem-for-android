//go:build !linux && !android

package vfs

import "errors"

func renameNoReplace(oldPath, newPath string) error {
	return errors.ErrUnsupported
}
