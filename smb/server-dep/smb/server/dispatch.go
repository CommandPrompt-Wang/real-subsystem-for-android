package server

import (
	"context"
	"encoding/binary"
	"errors"
	"fmt"
	"strings"

	"github.com/sonroyaalmerol/go-smb-server/smb/auth"
	"github.com/sonroyaalmerol/go-smb-server/smb/encryption"
	"github.com/sonroyaalmerol/go-smb-server/smb/signing"
	"github.com/sonroyaalmerol/go-smb-server/smb/vfs"
	"github.com/sonroyaalmerol/go-smb-server/smb/wire"
)

func (c *conn) dispatch(ctx context.Context, msg []byte, hdr *wire.Header, lastFileId *[16]byte, related bool) uint32 {
	var sess *session
	var tr *tree
	if requiresSession(hdr.Command) {
		sess = c.getSession(hdr.SessionId)
		if sess == nil || !sess.authenticated {
			if hdr.Command == wire.CmdSessionSetup {
			} else {
				return c.errBody(wire.StatusUserSessionDeleted)
			}
		}
		if sess != nil {
			tr = sess.getTree(hdr.TreeId)
			if requiresTree(hdr.Command) && tr == nil {
				return c.errBody(wire.StatusNetworkNameDeleted)
			}
		}
	}

	switch hdr.Command {
	case wire.CmdNegotiate:
		return c.handleNegotiate(msg, hdr)
	case wire.CmdSessionSetup:
		return c.handleSessionSetup(ctx, msg, hdr)
	case wire.CmdLogoff:
		return c.handleLogoff(ctx, hdr, sess)
	case wire.CmdTreeConnect:
		return c.handleTreeConnect(msg, hdr, sess)
	case wire.CmdTreeDisconnect:
		return c.handleTreeDisconnect(ctx, hdr, sess, tr)
	case wire.CmdCreate:
		return c.handleCreate(ctx, msg, hdr, tr, lastFileId)
	case wire.CmdClose:
		return c.handleClose(ctx, msg, tr)
	case wire.CmdRead:
		return c.handleRead(ctx, msg, tr)
	case wire.CmdWrite:
		return c.handleWrite(ctx, msg, tr)
	case wire.CmdQueryDirectory:
		return c.handleQueryDirectory(ctx, msg, tr)
	case wire.CmdQueryInfo:
		return c.handleQueryInfo(ctx, msg, tr)
	case wire.CmdSetInfo:
		return c.handleSetInfo(ctx, msg, tr)
	case wire.CmdFlush:
		return c.handleFlush(ctx, msg, tr)
	case wire.CmdLock:
		return c.handleLock(ctx, msg, tr)
	case wire.CmdIoctl:
		return c.handleIoctl(ctx, msg, tr)
	case wire.CmdEcho:
		return c.handleEcho(hdr)
	case wire.CmdOplockBreak:
		return c.handleOplockBreak(msg)
	default:
		return c.errBody(wire.StatusNotImplemented)
	}
}

func requiresSession(cmd uint16) bool {
	switch cmd {
	case wire.CmdNegotiate:
		return false
	default:
		return true
	}
}

func requiresTree(cmd uint16) bool {
	switch cmd {
	case wire.CmdTreeConnect, wire.CmdSessionSetup, wire.CmdLogoff, wire.CmdEcho, wire.CmdNegotiate:
		return false
	default:
		return true
	}
}

func (c *conn) errBody(status uint32) uint32 {
	var e wire.ErrorResponse
	c.out = e.Append(c.out)
	return status
}

func (c *conn) handleNegotiate(msg []byte, hdr *wire.Header) uint32 {
	if c.negotiated {
		return c.errBody(wire.StatusInvalidParameter)
	}
	var req wire.NegotiateRequest
	if err := req.Parse(msg[wire.HeaderSize:]); err != nil {
		return c.errBody(wire.StatusInvalidParameter)
	}
	maxDialect := c.srv.dialect
	if c.srv.requireEnc && maxDialect > wire.DialectSMB302 {
		maxDialect = wire.DialectSMB302
	}
	dialect := pickDialect(req.Dialects, maxDialect)
	if dialect == 0 {
		return c.errBody(wire.StatusNotSupported)
	}
	smb21ReadOnly := dialect == wire.DialectSMB21 && len(c.srv.smb21Shares) > 0
	if c.srv.requireEnc && !smb21ReadOnly && (dialect < wire.DialectSMB30 || req.Capabilities&wire.CapEncryption == 0) {
		c.log.Warn("SMB client did not offer SMB 3 encryption", "dialect", fmt.Sprintf("0x%04x", dialect))
		return c.errBody(wire.StatusNotSupported)
	}
	c.negotiated = true
	c.smb21ReadOnly = smb21ReadOnly
	c.dialect = dialect
	c.clientCaps = req.Capabilities
	c.clientGUID = req.ClientGuid
	c.clientMode = req.SecurityMode

	resp := wire.NegotiateResponse{
		SecurityMode:    wire.SigningEnabled,
		DialectRevision: dialect,
		ServerGuid:      c.srv.guid,
		Capabilities:    c.negotiateCapabilities(),
		MaxTransactSize: c.srv.maxTransact,
		MaxReadSize:     c.srv.maxRead,
		MaxWriteSize:    c.srv.maxWrite,
	}
	if dialect == wire.DialectSMB311 {
		resp.Contexts = append(resp.Contexts, wire.NegotiateContext{
			Type: wire.CtxPreauthIntegrity,
			Data: []byte{0x01, 0x00,
				0x00, 0x00,
				0x01, 0x00},
		})
	}
	c.out = resp.Append(c.out)
	return wire.StatusSuccess
}

func pickDialect(offered []uint16, maxDialect uint16) uint16 {
	var best uint16
	for _, d := range offered {
		if d > maxDialect {
			continue
		}
		if d == wire.DialectSMB202 || d == wire.DialectSMB21 ||
			d == wire.DialectSMB30 || d == wire.DialectSMB302 || d == wire.DialectSMB311 {
			if d > best {
				best = d
			}
		}
	}
	return best
}

func (c *conn) handleSessionSetup(ctx context.Context, msg []byte, hdr *wire.Header) uint32 {
	if len(c.srv.smb21Shares) > 0 && !c.negotiated {
		return c.errBody(wire.StatusInvalidParameter)
	}
	var req wire.SessionSetupRequest
	if err := req.Parse(msg); err != nil {
		return c.errBody(wire.StatusInvalidParameter)
	}
	sess := c.getSession(hdr.SessionId)
	if sess == nil {
		sess = &session{
			auth:  c.srv.authFactory(),
			trees: make(map[uint32]*tree),
		}
		c.nextSess++
		sessID := c.nextSess
		c.sessions[sessID] = sess
		hdr.SessionId = sessID
	}

	result, err := sess.auth.Accept(ctx, req.SecurityBuffer)
	if err != nil {
		if errors.Is(err, auth.ErrLogonFailed) {
			c.log.Warn("SMB credentials rejected")
			return c.errBody(wire.StatusLogonFailure)
		}
		c.log.Warn("SMB authentication token rejected")
		return c.errBody(wire.StatusAccessDenied)
	}

	ssr := wire.SessionSetupResponse{
		SecurityBuffer: result.OutputToken,
	}
	if c.requiresEncryption() {
		ssr.SessionFlags |= wire.SessionFlagEncryptData
	}
	if result.Identity != nil {
		sess.identity = result.Identity
		sess.authenticated = true
		if c.dialect < wire.DialectSMB30 {
			sess.signer = signing.NewHMACSigner(result.SessionKey)
		} else {
			sess.signer, _ = signing.NewSigner(signing.DeriveSigningKey(result.SessionKey))
		}
		sess.encryptionKey = encryption.DeriveServerEncryptionKey(result.SessionKey)
		sess.decryptionKey = encryption.DeriveServerDecryptionKey(result.SessionKey)
		sess.requireEncrypt = c.requiresEncryption()
	}
	c.out = ssr.Append(c.out)
	if sess.authenticated {
		return wire.StatusSuccess
	}
	return wire.StatusMoreProcessingRequired
}

func (c *conn) handleLogoff(ctx context.Context, hdr *wire.Header, sess *session) uint32 {
	if sess != nil {
		for _, t := range sess.trees {
			c.closeAllOpens(ctx, t)
		}
		c.loggedOff = append(c.loggedOff, hdr.SessionId)
	}
	var r wire.LogoffResponse
	c.out = r.Append(c.out)
	return wire.StatusSuccess
}

func (c *conn) handleTreeConnect(msg []byte, hdr *wire.Header, sess *session) uint32 {
	var req wire.TreeConnectRequest
	if err := req.Parse(msg); err != nil {
		return c.errBody(wire.StatusInvalidParameter)
	}
	shareName := parseShareName(wire.UTF16FromBytes(req.Path))
	if strings.EqualFold(shareName, "IPC$") {
		shareName = "IPC$"
	}
	sh, ok := c.srv.shareByName[shareName]
	if c.smb21ReadOnly && shareName != "IPC$" {
		sh, ok = c.srv.smb21Shares[shareName]
	}
	if !ok {
		return c.errBody(wire.StatusBadNetworkName)
	}

	treeID := sess.nextTreeID
	sess.nextTreeID++
	sess.trees[treeID] = &tree{
		share: sh,
		opens: make(map[[16]byte]*openHandle),
		locks: newLockMgrSet(),
	}
	hdr.TreeId = treeID

	maximalAccess := uint32(0x001f01ff)
	shareType := wire.ShareTypeDisk
	shareFlags := uint32(0x00000030)
	if shareName == "IPC$" {
		shareType = wire.ShareTypePipe
		shareFlags = 0
	}
	if isReadOnlyBackend(sh.Backend()) {
		// READ_CONTROL, SYNCHRONIZE, and file read/execute access.
		maximalAccess = 0x001200a9
	}
	resp := wire.TreeConnectResponse{
		ShareType:     shareType,
		ShareFlags:    shareFlags,
		Capabilities:  0,
		MaximalAccess: maximalAccess,
	}
	c.out = resp.Append(c.out)
	return wire.StatusSuccess
}

func isReadOnlyBackend(backend vfs.Backend) bool {
	ro, ok := backend.(interface{ ReadOnly() bool })
	return ok && ro.ReadOnly()
}

func parseShareName(unc string) string {
	s := strings.TrimLeft(unc, `\`)
	if i := strings.IndexByte(s, '\\'); i >= 0 {
		s = s[i+1:]
	}
	if i := strings.IndexByte(s, '\\'); i >= 0 {
		s = s[:i]
	}
	return s
}

func (c *conn) handleTreeDisconnect(ctx context.Context, hdr *wire.Header, sess *session, tr *tree) uint32 {
	if tr != nil {
		c.closeAllOpens(ctx, tr)
		delete(sess.trees, hdr.TreeId)
	}
	var r wire.TreeDisconnectResponse
	c.out = r.Append(c.out)
	return wire.StatusSuccess
}

func (c *conn) closeAllOpens(ctx context.Context, tr *tree) {
	for _, oh := range tr.opens {
		_ = oh.h.Close(ctx)
	}
	tr.opens = make(map[[16]byte]*openHandle)
}

func (c *conn) handleCreate(ctx context.Context, msg []byte, hdr *wire.Header, tr *tree, lastFileId *[16]byte) uint32 {
	var req wire.CreateRequest
	if err := req.Parse(msg); err != nil {
		return c.errBody(wire.StatusInvalidParameter)
	}
	if isReadOnlyBackend(tr.share.Backend()) {
		const writeAccess = 0x00000002 | 0x00000004 | 0x00000010 | 0x00000100 | 0x00010000 | 0x00040000 | 0x00080000 | 0x10000000 | 0x40000000
		if req.CreateDisposition != wire.FileOpen || req.CreateOptions&wire.FileDeleteOnClose != 0 || req.DesiredAccess&writeAccess != 0 {
			return c.errBody(wire.StatusAccessDenied)
		}
	}
	name := wire.UTF16FromBytes(req.Name)
	if req.CreateOptions&wire.FileDeleteOnClose != 0 {
		if _, ok := tr.share.Backend().(vfs.Remover); !ok {
			return c.errBody(wire.StatusNotSupported)
		}
	}
	opts := vfs.OpenOptions{
		Path:             name,
		Disposition:      req.CreateDisposition,
		CreateDir:        req.CreateOptions&wire.FileDirectoryFile != 0,
		OpenReparsePoint: req.CreateOptions&wire.FileOpenReparsePoint != 0,
		DesiredAccess:    req.DesiredAccess,
		ShareAccess:      req.ShareAccess,
	}
	h, err := tr.share.Backend().Open(ctx, opts)
	if err != nil {
		return c.errBody(osErrToStatus(err))
	}
	fi, err := h.Stat(ctx)
	if err != nil {
		_ = h.Close(ctx)
		return c.errBody(osErrToStatus(err))
	}

	tr.nextID++
	fid := makeFileID(hdr.SessionId, hdr.TreeId, tr.nextID)
	oh := &openHandle{h: h, fileId: fid, path: name, desiredAccess: req.DesiredAccess, deletePending: req.CreateOptions&wire.FileDeleteOnClose != 0}
	tr.opens[fid] = oh
	*lastFileId = fid

	action := wire.FileOpened
	switch req.CreateDisposition {
	case wire.FileCreate:
		action = wire.FileCreated
	case wire.FileSupersede, wire.FileOverwriteIf:
		action = wire.FileOverwritten
	}

	var oplock uint8
	if req.RequestedOplockLevel != 0 && !c.srv.disableOplocks {
		if tr.oplocks == nil {
			tr.oplocks = newOplockTable()
		}
		info := &oplockInfo{fileId: fid, sessID: hdr.SessionId, treeID: hdr.TreeId, path: name}
		if tr.oplocks.grant(name, info) {
			oplock = req.RequestedOplockLevel
		} else {
			if broken := tr.oplocks.breakOplock(name); broken != nil {
				c.sendOplockBreak(broken)
			}
		}
	}

	resp := wire.CreateResponse{
		OplockLevel:    oplock,
		CreateAction:   action,
		CreationTime:   wire.TimeToFiletime(fi.CreationTime),
		LastAccessTime: wire.TimeToFiletime(fi.LastAccess),
		LastWriteTime:  wire.TimeToFiletime(fi.LastWrite),
		ChangeTime:     wire.TimeToFiletime(fi.ChangeTime),
		AllocationSize: fi.AllocatedSize(),
		EndOfFile:      uint64(fi.Size),
		FileAttributes: toFileAttributes(fi),
		FileId:         fid,
	}
	c.out = resp.Append(c.out)
	return wire.StatusSuccess
}

func toFileAttributes(fi vfs.FileInfo) uint32 {
	var attributes uint32
	if fi.IsDir {
		attributes = 0x10
	} else {
		attributes = 0x20
	}
	if fi.IsReparsePoint {
		attributes |= 0x400
	}
	return attributes
}

func (c *conn) handleClose(ctx context.Context, msg []byte, tr *tree) uint32 {
	var req wire.CloseRequest
	if err := req.Parse(msg); err != nil {
		return c.errBody(wire.StatusInvalidParameter)
	}
	oh, ok := tr.opens[req.FileId]
	if !ok {
		return c.errBody(wire.StatusInvalidHandle)
	}
	fi, statErr := oh.h.Stat(ctx)
	closeErr := oh.h.Close(ctx)
	delete(tr.opens, req.FileId)
	if tr.oplocks != nil {
		tr.oplocks.release(oh.path)
	}

	if closeErr != nil {
		return c.errBody(osErrToStatus(closeErr))
	}

	if _, handleDeletes := oh.h.(vfs.DeleteDispositionHandle); oh.deletePending && !handleDeletes {
		if rm, ok := tr.share.Backend().(vfs.Remover); ok {
			if rmErr := rm.Remove(ctx, oh.path); rmErr != nil {
				return c.errBody(osErrToStatus(rmErr))
			}
		}
	}

	resp := wire.CloseResponse{Flags: req.Flags & wire.CloseFlagPostQueryAttrib}
	if statErr == nil {
		resp.CreationTime = wire.TimeToFiletime(fi.CreationTime)
		resp.LastAccessTime = wire.TimeToFiletime(fi.LastAccess)
		resp.LastWriteTime = wire.TimeToFiletime(fi.LastWrite)
		resp.ChangeTime = wire.TimeToFiletime(fi.ChangeTime)
		resp.AllocationSize = fi.AllocatedSize()
		resp.EndOfFile = uint64(fi.Size)
		resp.FileAttributes = toFileAttributes(fi)
	}
	c.out = resp.Append(c.out)
	return wire.StatusSuccess
}

func (c *conn) handleRead(ctx context.Context, msg []byte, tr *tree) uint32 {
	var req wire.ReadRequest
	if err := req.Parse(msg); err != nil {
		return c.errBody(wire.StatusInvalidParameter)
	}
	oh, ok := tr.opens[req.FileId]
	if !ok {
		return c.errBody(wire.StatusInvalidHandle)
	}
	respStart := len(c.out)
	c.out = wire.ReadResponseAlloc(c.out, int(req.Length))
	n, err := oh.h.Read(ctx, int64(req.Offset), wire.ReadResponseData(c.out, respStart))
	if err != nil && !errors.Is(err, errEOF) {
		c.out = c.out[:respStart]
		return c.errBody(osErrToStatus(err))
	}
	if n == 0 {
		c.out = c.out[:respStart]
		return c.errBody(wire.StatusEndOfFile)
	}
	c.out = wire.ReadResponseSetCount(c.out, respStart, n)
	return wire.StatusSuccess
}

func (c *conn) handleWrite(ctx context.Context, msg []byte, tr *tree) uint32 {
	var req wire.WriteRequest
	if err := req.Parse(msg); err != nil {
		return c.errBody(wire.StatusInvalidParameter)
	}
	oh, ok := tr.opens[req.FileId]
	if !ok {
		return c.errBody(wire.StatusInvalidHandle)
	}
	n, err := oh.h.Write(ctx, int64(req.Offset), req.Data)
	if err != nil {
		return c.errBody(osErrToStatus(err))
	}
	c.out = wire.WriteResponseAppend(c.out, uint32(n))
	return wire.StatusSuccess
}

func (c *conn) handleQueryDirectory(ctx context.Context, msg []byte, tr *tree) uint32 {
	var req wire.QueryDirectoryRequest
	if err := req.Parse(msg); err != nil {
		return c.errBody(wire.StatusInvalidParameter)
	}
	oh, ok := tr.opens[req.FileId]
	if !ok {
		return c.errBody(wire.StatusInvalidHandle)
	}

	entryMinSize := wire.FileDirInfoMinSize
	encoder := wire.AppendFileDirInfo
	switch req.FileInformationClass {
	case wire.FileDirectoryInformation:
	case wire.FileIdBothDirectoryInformation:
		entryMinSize = wire.FileIdBothDirInfoMinSize
		encoder = wire.AppendFileIdBothDirInfo
	case wire.FileFullDirectoryInformation:
		entryMinSize = wire.FileFullDirInfoMinSize
		encoder = wire.AppendFileFullDirInfo
	case wire.FileBothDirectoryInformation:
		entryMinSize = wire.FileBothDirInfoMinSize
		encoder = wire.AppendFileBothDirInfo
	case wire.FileNamesInformation:
		entryMinSize = wire.FileNamesInfoMinSize
		encoder = wire.AppendFileNamesInfo
	default:
		return c.errBody(wire.StatusInvalidParameter)
	}
	if req.OutputBufferLength < uint32(entryMinSize) {
		return c.errBody(wire.StatusInfoLengthMismatch)
	}

	oh.enumMu.Lock()
	defer oh.enumMu.Unlock()
	firstQuery := !oh.enumStarted
	if firstQuery || req.Flags&(wire.QueryDirRestartScans|wire.QueryDirReopen) != 0 {
		pattern := wire.UTF16FromBytes(req.FileName)
		if pattern == "" {
			pattern = oh.enumPattern
			if pattern == "" {
				pattern = "*"
			}
		}
		var entries []vfs.FileInfo
		for fi, err := range oh.h.Enumerate(ctx, pattern) {
			if err != nil {
				return c.errBody(osErrToStatus(err))
			}
			entries = append(entries, fi)
		}
		oh.enumEntries = entries
		oh.enumIndex = 0
		oh.enumPattern = pattern
		oh.enumStarted = true
	}
	if oh.enumIndex == len(oh.enumEntries) {
		if firstQuery {
			return c.errBody(wire.StatusNoSuchFile)
		}
		return c.errBody(wire.StatusNoMoreFiles)
	}

	const bodyFixed = 8
	bodyStart := len(c.out)
	c.out = append(c.out, make([]byte, bodyFixed)...)
	bufStart := len(c.out)

	var prevEntryStart = -1
	status := wire.StatusSuccess
	for oh.enumIndex < len(oh.enumEntries) {
		fi := oh.enumEntries[oh.enumIndex]
		entrySize := entryMinSize + len(wire.UTF16ToBytes(fi.Name))
		remaining := int(req.OutputBufferLength) - (len(c.out) - bufStart)
		if entrySize > remaining && prevEntryStart >= 0 {
			break
		}
		encFi := wire.FileInfo{
			Name:           fi.Name,
			FileID:         fi.FileID,
			EndOfFile:      uint64(fi.Size),
			AllocationSize: fi.AllocatedSize(),
			FileAttributes: toFileAttributes(fi),
			CreationTime:   wire.TimeToFiletime(fi.CreationTime),
			LastAccessTime: wire.TimeToFiletime(fi.LastAccess),
			LastWriteTime:  wire.TimeToFiletime(fi.LastWrite),
			ChangeTime:     wire.TimeToFiletime(fi.ChangeTime),
		}
		if fi.IsReparsePoint {
			encFi.ReparseTag = wire.IOReparseTagSymlink
		}
		var entryStart int
		c.out, entryStart = encoder(c.out, encFi)
		if prevEntryStart >= 0 {
			wire.SetNextEntryOffset(c.out, prevEntryStart, entryStart)
		}
		prevEntryStart = entryStart
		if entrySize > remaining {
			c.out = c.out[:entryStart+remaining]
			status = wire.StatusBufferOverflow
			break
		}
		oh.enumIndex++
		if len(c.out)-bufStart > int(req.OutputBufferLength) {
			c.out = c.out[:bufStart+int(req.OutputBufferLength)]
			break
		}
		if req.Flags&wire.QueryDirReturnSingle != 0 {
			break
		}
	}

	bufLen := len(c.out) - bufStart
	binary.LittleEndian.PutUint16(c.out[bodyStart:bodyStart+2], 9)
	binary.LittleEndian.PutUint16(c.out[bodyStart+2:bodyStart+4], uint16(bufStart))
	binary.LittleEndian.PutUint32(c.out[bodyStart+4:bodyStart+8], uint32(bufLen))
	return status
}

func (c *conn) handleEcho(hdr *wire.Header) uint32 {
	c.out = append(c.out, 0x04, 0x00, 0x00, 0x00)
	return wire.StatusSuccess
}
