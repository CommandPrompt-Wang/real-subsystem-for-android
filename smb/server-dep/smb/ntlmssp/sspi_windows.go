package ntlmssp

import (
	"context"
	"fmt"
	"syscall"
	"unsafe"

	"github.com/sonroyaalmerol/go-smb-server/smb/auth"
)

var securityDLL = syscall.NewLazyDLL("secur32.dll")
var acquireCredentials = securityDLL.NewProc("AcquireCredentialsHandleW")
var acceptSecurityContext = securityDLL.NewProc("AcceptSecurityContext")
var querySecurityToken = securityDLL.NewProc("QuerySecurityContextToken")
var querySecurityAttributes = securityDLL.NewProc("QueryContextAttributesW")
var freeSecurityBuffer = securityDLL.NewProc("FreeContextBuffer")
var freeCredentials = securityDLL.NewProc("FreeCredentialsHandle")
var deleteSecurityContext = securityDLL.NewProc("DeleteSecurityContext")

type securityHandle struct{ low, high uintptr }
type securityBuffer struct {
	size, kind uint32
	data       *byte
}
type securityDescriptor struct {
	version, count uint32
	buffer         *securityBuffer
}

type windowsAuthenticator struct {
	credentials, securityContext securityHandle
	sid                          string
	direct                       bool
}

func NewWindowsServer() (auth.Factory, error) {
	token, err := syscall.OpenCurrentProcessToken()
	if err != nil {
		return nil, err
	}
	defer token.Close()
	user, err := token.GetTokenUser()
	if err != nil {
		return nil, err
	}
	sid, err := user.User.Sid.String()
	if err != nil {
		return nil, err
	}
	return func() auth.Authenticator { return &windowsAuthenticator{sid: sid} }, nil
}

func (s *windowsAuthenticator) Close() {
	if s.securityContext != (securityHandle{}) {
		deleteSecurityContext.Call(uintptr(unsafe.Pointer(&s.securityContext)))
		s.securityContext = securityHandle{}
	}
	if s.credentials != (securityHandle{}) {
		freeCredentials.Call(uintptr(unsafe.Pointer(&s.credentials)))
		s.credentials = securityHandle{}
	}
}

func (s *windowsAuthenticator) Accept(_ context.Context, input []byte) (result auth.AcceptResult, err error) {
	defer func() {
		if err != nil || result.Identity != nil {
			s.Close()
		}
	}()
	first := s.credentials == (securityHandle{})
	if first {
		s.direct = isNTLMSSP(input)
	}
	msg, err := unwrapSPNEGOToken(input)
	if err != nil || len(msg) == 0 {
		return result, auth.ErrLogonFailed
	}
	var expiry int64
	if first {
		packageName := syscall.StringToUTF16Ptr("NTLM")
		const inbound = 1
		status, _, _ := acquireCredentials.Call(0, uintptr(unsafe.Pointer(packageName)), inbound, 0, 0, 0, 0,
			uintptr(unsafe.Pointer(&s.credentials)), uintptr(unsafe.Pointer(&expiry)))
		if status != 0 {
			return result, fmt.Errorf("Windows SMB credentials: 0x%08x", uint32(status))
		}
	}

	const tokenBuffer = 2
	in := securityBuffer{uint32(len(msg)), tokenBuffer, &msg[0]}
	out := securityBuffer{kind: tokenBuffer}
	inputDesc := securityDescriptor{count: 1, buffer: &in}
	outputDesc := securityDescriptor{count: 1, buffer: &out}
	var attributes uint32
	var previous *securityHandle
	if !first {
		previous = &s.securityContext
	}
	// Connection-oriented NTLM with a provider-allocated response token.
	const requested = 0x800 | 0x100 | 0x20000
	const nativeRepresentation = 0x10
	status, _, _ := acceptSecurityContext.Call(uintptr(unsafe.Pointer(&s.credentials)), uintptr(unsafe.Pointer(previous)),
		uintptr(unsafe.Pointer(&inputDesc)), requested, nativeRepresentation, uintptr(unsafe.Pointer(&s.securityContext)),
		uintptr(unsafe.Pointer(&outputDesc)), uintptr(unsafe.Pointer(&attributes)), uintptr(unsafe.Pointer(&expiry)))
	if out.data != nil {
		defer freeSecurityBuffer.Call(uintptr(unsafe.Pointer(out.data)))
	}
	const continueNeeded = 0x00090312
	if status == continueNeeded && first && out.size > 0 {
		response := append([]byte(nil), unsafe.Slice(out.data, out.size)...)
		if !s.direct {
			response, err = wrapSPNEGOChallenge(response)
		}
		return auth.AcceptResult{OutputToken: response}, err
	}
	if status != 0 || first {
		return result, auth.ErrLogonFailed
	}

	var token syscall.Token
	status, _, _ = querySecurityToken.Call(uintptr(unsafe.Pointer(&s.securityContext)), uintptr(unsafe.Pointer(&token)))
	if status != 0 {
		return result, auth.ErrLogonFailed
	}
	defer token.Close()
	user, err := token.GetTokenUser()
	if err != nil {
		return result, auth.ErrLogonFailed
	}
	sid, err := user.User.Sid.String()
	if err != nil || sid != s.sid {
		return result, auth.ErrLogonFailed
	}
	var key struct {
		size uint32
		data *byte
	}
	const sessionKeyAttribute = 9
	status, _, _ = querySecurityAttributes.Call(uintptr(unsafe.Pointer(&s.securityContext)), sessionKeyAttribute, uintptr(unsafe.Pointer(&key)))
	if status != 0 {
		return result, auth.ErrLogonFailed
	}
	if key.data != nil {
		defer freeSecurityBuffer.Call(uintptr(unsafe.Pointer(key.data)))
	}
	if key.size != 16 || key.data == nil {
		return result, auth.ErrLogonFailed
	}
	result.SessionKey = append([]byte(nil), unsafe.Slice(key.data, key.size)...)
	result.Identity = &auth.Identity{SID: sid}
	if !s.direct {
		result.OutputToken, err = wrapSPNEGOAccept()
	}
	return result, err
}
