package velda

import (
	"encoding/binary"
	"strings"
	"unsafe"
)

const (
	actionContinue int32 = 0
	actionRespond  int32 = 1
	actionReject   int32 = 2

	opHeaderSet byte = 1
	opHeaderDel byte = 2
	opBodySet   byte = 3
	opRespond   byte = 4
	opReject    byte = 5
	opSetStatus byte = 6

	etpEntryLen = 16
)

var exchangeArena [131072]byte

type ctxHeader struct {
	phase        uint32
	method       uint32
	status       uint32
	pathPtr      uint32
	pathLen      uint32
	queryPtr     uint32
	queryLen     uint32
	clientIPPtr  uint32
	clientIPLen  uint32
	headerBufPtr uint32
	headerBufLen uint32
	bodyPtr      uint32
	bodyLen      uint32
	mutLogPtr    uint32
	mutLogCap    uint32
	mutLogLen    uint32
	logBufPtr    uint32
	logBufCap    uint32
	logWritten   uint32
	logFlags     uint32
	envBufPtr    uint32
	envBufLen    uint32
	etpBufPtr    uint32
	etpBufLen    uint32
}

var (
	activeCtx        *ctxHeader
	containerHandler func(*Request) Response
	scriptHandler    func(*Request) Action
)

// HandleContainer registers the entrypoint for a Serverless Container.
func HandleContainer(fn func(*Request) Response) {
	containerHandler = fn
	scriptHandler = nil
}

// HandleScript registers the entrypoint for an inline custom_script Plugin.
func HandleScript(fn func(*Request) Action) {
	scriptHandler = fn
	containerHandler = nil
}

func dispatchHandle(ctxPtr int32) int32 {
	// SAFETY: Host passes linear memory pointer to the initialized 96-byte CtxHeader.
	ctx := (*ctxHeader)(unsafe.Pointer(uintptr(uint32(ctxPtr))))
	activeCtx = ctx
	req := &Request{ctx: ctx}

	var code int32
	switch {
	case containerHandler != nil:
		code = writeResponse(containerHandler(req))
	case scriptHandler != nil:
		code = writeAction(scriptHandler(req))
	default:
		code = writeResponse(Text(500, "no handler registered"))
	}

	activeCtx = nil
	return code
}

func ptrBytes(ptr, length uint32) []byte {
	if ptr == 0 || length == 0 {
		return nil
	}
	// SAFETY: Host populated [ptr .. ptr+length) inside guest linear memory.
	return unsafe.Slice((*byte)(unsafe.Pointer(uintptr(ptr))), length)
}

func bytesPtr(b []byte) int32 {
	if len(b) == 0 {
		return 0
	}
	return int32(uintptr(unsafe.Pointer(&b[0])))
}

func lookupBakedEnv(raw []byte, key string) (string, bool) {
	if len(raw) < 4 {
		return "", false
	}
	count := int(binary.LittleEndian.Uint32(raw[0:4]))
	for i := 0; i < count; i++ {
		off := 4 + i*16
		if off+16 > len(raw) {
			return "", false
		}
		klen := int(binary.LittleEndian.Uint32(raw[off : off+4]))
		vlen := int(binary.LittleEndian.Uint32(raw[off+4 : off+8]))
		koff := int(binary.LittleEndian.Uint32(raw[off+8 : off+12]))
		voff := int(binary.LittleEndian.Uint32(raw[off+12 : off+16]))
		if klen == len(key) && koff+klen <= len(raw) && string(raw[koff:koff+klen]) == key {
			if voff+vlen <= len(raw) {
				return string(raw[voff : voff+vlen]), true
			}
			return "", false
		}
	}
	return "", false
}

func lookupBakedEtp(raw []byte, etpID string) (uint16, string, bool) {
	if len(raw) < 4 {
		return 0, "", false
	}
	count := int(binary.LittleEndian.Uint32(raw[0:4]))
	for i := 0; i < count; i++ {
		off := 4 + i*etpEntryLen
		if off+etpEntryLen > len(raw) {
			return 0, "", false
		}
		idOff := int(binary.LittleEndian.Uint32(raw[off : off+4]))
		idLen := int(binary.LittleEndian.Uint16(raw[off+4 : off+6]))
		kindLen := int(binary.LittleEndian.Uint16(raw[off+6 : off+8]))
		kindOff := int(binary.LittleEndian.Uint32(raw[off+8 : off+12]))
		bindingIdx := binary.LittleEndian.Uint16(raw[off+12 : off+14])
		if idLen == len(etpID) && idOff+idLen <= len(raw) && string(raw[idOff:idOff+idLen]) == etpID {
			if kindOff+kindLen <= len(raw) {
				return bindingIdx, string(raw[kindOff : kindOff+kindLen]), true
			}
			return 0, "", false
		}
	}
	return 0, "", false
}

func lookupClonedHeader(raw []byte, name string) (string, bool) {
	if len(raw) < 8 {
		return "", false
	}
	count := int(binary.LittleEndian.Uint32(raw[0:4]))
	tagsAligned := (count + 3) &^ 3
	entriesOff := 8 + tagsAligned
	for i := 0; i < count; i++ {
		eOff := entriesOff + i*12
		if eOff+12 > len(raw) {
			return "", false
		}
		nOff := int(binary.LittleEndian.Uint32(raw[eOff : eOff+4]))
		vOff := int(binary.LittleEndian.Uint32(raw[eOff+4 : eOff+8]))
		nLen := int(binary.LittleEndian.Uint16(raw[eOff+8 : eOff+10]))
		vLen := int(binary.LittleEndian.Uint16(raw[eOff+10 : eOff+12]))
		if nOff+nLen > len(raw) || vOff+vLen > len(raw) {
			continue
		}
		if strings.EqualFold(string(raw[nOff:nOff+nLen]), name) {
			return string(raw[vOff : vOff+vLen]), true
		}
	}
	return "", false
}

func writeLogLine(msg []byte) {
	ctx := activeCtx
	if ctx == nil || ctx.logBufPtr == 0 || ctx.logBufCap == 0 {
		return
	}
	capN := int(ctx.logBufCap)
	written := int(ctx.logWritten)
	if written > capN {
		written = capN
	}
	avail := capN - written
	if avail <= 0 {
		ctx.logFlags |= 1
		return
	}
	buf := ptrBytes(ctx.logBufPtr, ctx.logBufCap)
	need := len(msg) + 1
	if need <= avail {
		copy(buf[written:], msg)
		written += len(msg)
		buf[written] = '\n'
		written++
	} else {
		copyLen := avail - 1
		if copyLen > len(msg) {
			copyLen = len(msg)
		}
		if copyLen > 0 {
			copy(buf[written:], msg[:copyLen])
			written += copyLen
		}
		if written < capN {
			buf[written] = '\n'
			written++
		}
		ctx.logFlags |= 1
	}
	ctx.logWritten = uint32(written)
}

func appendMutBytes(chunks ...[]byte) bool {
	ctx := activeCtx
	if ctx == nil || ctx.mutLogPtr == 0 {
		return false
	}
	total := 0
	for _, c := range chunks {
		total += len(c)
	}
	cur := int(ctx.mutLogLen)
	capN := int(ctx.mutLogCap)
	if cur+total > capN {
		return false
	}
	dst := ptrBytes(ctx.mutLogPtr, ctx.mutLogCap)
	off := cur
	for _, c := range chunks {
		copy(dst[off:], c)
		off += len(c)
	}
	ctx.mutLogLen = uint32(off)
	return true
}
