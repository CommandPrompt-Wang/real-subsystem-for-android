package server

import (
	"testing"

	"github.com/sonroyaalmerol/go-smb-server/smb/vfs"
	"github.com/sonroyaalmerol/go-smb-server/smb/wire"
)

func TestSharingViolationStatus(t *testing.T) {
	if status := osErrToStatus(vfs.ErrSharingViolation); status != wire.StatusSharingViolation {
		t.Fatalf("sharing violation mapped to %x", status)
	}
}
