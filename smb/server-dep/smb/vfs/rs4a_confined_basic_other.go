//go:build !windows

package vfs

import (
	"errors"
	"os"
)

func setConfinedBasic(_ *os.File, _ *SetInfoRequest) error { return errors.ErrUnsupported }
