package server

import (
	"encoding/binary"
	"errors"

	"github.com/sonroyaalmerol/go-smb-server/smb/encryption"
	"github.com/sonroyaalmerol/go-smb-server/smb/wire"
)

func (c *conn) openTransform(transform []byte) ([]byte, error) {
	if len(transform) < encryption.TransformHeaderSize {
		return nil, errors.New("server: transform shorter than header")
	}
	sessID := binary.LittleEndian.Uint64(transform[44:52])
	sess := c.getSession(sessID)
	if sess == nil || sess.decryptionKey == nil {
		return nil, errors.New("server: no decryption key for session")
	}
	if sess.decCCM == nil {
		ccm, err := encryption.NewAESCCM(sess.decryptionKey)
		if err != nil {
			return nil, err
		}
		sess.decCCM = ccm
	}
	return sess.decCCM.Open(transform)
}

func (c *conn) sealResponse(out []byte) ([]byte, error) {
	if len(out) < wire.HeaderSize {
		return nil, errors.New("server: response shorter than header")
	}
	cmd := binary.LittleEndian.Uint16(out[12:14])
	if cmd == wire.CmdNegotiate || cmd == wire.CmdSessionSetup {
		return out, nil
	}
	sessID := binary.LittleEndian.Uint64(out[40:48])
	sess := c.getSession(sessID)
	if sess == nil && c.srv != nil && c.requiresEncryption() {
		return nil, errors.New("server: response session not found")
	}
	if sess == nil || !sess.requireEncrypt {
		return out, nil
	}
	if sess.encryptionKey == nil {
		return nil, errors.New("server: missing response encryption key")
	}
	if sess.encCCM == nil {
		ccm, err := encryption.NewAESCCM(sess.encryptionKey)
		if err != nil {
			return nil, err
		}
		sess.encCCM = ccm
	}
	sealed, err := sess.encCCM.Seal(out, sessID)
	if err != nil {
		return nil, err
	}
	return sealed, nil
}

func (c *conn) negotiateCapabilities() uint32 {
	caps := wire.CapLargeMTU
	if c.requiresEncryption() {
		caps |= wire.CapEncryption
	}
	return caps
}

func (c *conn) requiresEncryption() bool {
	return c.srv.requireEnc && !c.smb21ReadOnly
}
