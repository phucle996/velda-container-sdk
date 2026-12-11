package velda

import (
	"bytes"
	"encoding/binary"
	"fmt"
	"strings"
)

const (
	defaultOutCap = 65536

	verbGet    uint16 = 1
	verbSet    uint16 = 2
	verbDel    uint16 = 3
	verbIncr   uint16 = 4
	verbExpire uint16 = 5
	verbHGet   uint16 = 6
	verbHSet   uint16 = 7

	verbQuery uint16 = 10
	verbExec  uint16 = 11

	verbPublish uint16 = 31

	verbInvoke     uint16 = 40
	verbHTTPGet    uint16 = 41
	verbHTTPPost   uint16 = 42
	verbHTTPPut    uint16 = 43
	verbHTTPDelete uint16 = 44
	verbHTTPPatch  uint16 = 45

	verbRaw uint16 = 255

	statusOK               uint16 = 0
	statusNotFound         uint16 = 1
	statusInvalidRequest   uint16 = 2
	statusPermissionDenied uint16 = 3
	statusTimeout          uint16 = 4
	statusBackendError     uint16 = 5
	statusUnavailable      uint16 = 6

	hostErrInvalidBinding   int32 = -1
	hostErrDisabled         int32 = -2
	hostErrInvalidMemory    int32 = -3
	hostErrMalformedRequest int32 = -4
	hostErrOutputTooSmall   int32 = -5
	hostErrBudgetExceeded   int32 = -6

	reqHeaderLen   = 16
	respHeaderLen  = 12
	maxMetaEntries = 256
)

type EtpErrKind uint8

const (
	ErrNotBound EtpErrKind = iota + 1
	ErrKindMismatch
	ErrNotFound
	ErrTimeout
	ErrUnavailable
	ErrInvalidRequest
	ErrBudgetExceeded
	ErrBackend
	ErrProtocol
	ErrHost
)

type EtpError struct {
	Kind    EtpErrKind
	Message string
}

func (e *EtpError) Error() string { return e.Message }

func (e *EtpError) HTTPStatus() uint16 {
	switch e.Kind {
	case ErrNotFound:
		return 404
	case ErrTimeout:
		return 504
	case ErrUnavailable:
		return 503
	case ErrInvalidRequest:
		return 400
	case ErrBudgetExceeded:
		return 429
	case ErrBackend, ErrProtocol, ErrHost:
		return 502
	default:
		return 500
	}
}

type metaPair struct {
	key []byte
	val []byte
}

type rawResponse struct {
	status uint16
	flags  uint16
	meta   []metaPair
	body   []byte
}

func (r *rawResponse) metaStr(key string) (string, bool) {
	for _, m := range r.meta {
		if strings.EqualFold(string(m.key), key) {
			return string(m.val), true
		}
	}
	return "", false
}

func connectBinding(etpID, expectedKind string) (uint16, error) {
	if activeCtx == nil {
		return 0, &EtpError{Kind: ErrHost, Message: "no active container context"}
	}
	raw := ptrBytes(activeCtx.etpBufPtr, activeCtx.etpBufLen)
	idx, actualKind, ok := lookupBakedEtp(raw, etpID)
	if !ok {
		return 0, &EtpError{
			Kind:    ErrNotBound,
			Message: fmt.Sprintf("etp '%s' is not bound to this container", etpID),
		}
	}
	if actualKind != expectedKind {
		return 0, &EtpError{
			Kind:    ErrKindMismatch,
			Message: fmt.Sprintf("etp '%s' has kind '%s', expected '%s'", etpID, actualKind, expectedKind),
		}
	}
	return idx, nil
}

func encodeRequest(verb, flags uint16, target []byte, meta []metaPair, body []byte) []byte {
	metaBytes := 0
	for _, m := range meta {
		metaBytes += 6 + len(m.key) + len(m.val)
	}
	out := make([]byte, reqHeaderLen+len(target)+metaBytes+len(body))
	binary.LittleEndian.PutUint16(out[0:2], verb)
	binary.LittleEndian.PutUint16(out[2:4], flags)
	binary.LittleEndian.PutUint32(out[4:8], uint32(len(target)))
	binary.LittleEndian.PutUint32(out[8:12], uint32(len(meta)))
	binary.LittleEndian.PutUint32(out[12:16], uint32(len(body)))
	cur := reqHeaderLen
	copy(out[cur:], target)
	cur += len(target)
	for _, m := range meta {
		binary.LittleEndian.PutUint16(out[cur:cur+2], uint16(len(m.key)))
		binary.LittleEndian.PutUint32(out[cur+2:cur+6], uint32(len(m.val)))
		cur += 6
		copy(out[cur:], m.key)
		cur += len(m.key)
		copy(out[cur:], m.val)
		cur += len(m.val)
	}
	copy(out[cur:], body)
	return out
}

func decodeResponse(buf []byte) (*rawResponse, error) {
	if len(buf) < respHeaderLen {
		return nil, &EtpError{Kind: ErrProtocol, Message: "response envelope truncated"}
	}
	status := binary.LittleEndian.Uint16(buf[0:2])
	flags := binary.LittleEndian.Uint16(buf[2:4])
	metaCount := int(binary.LittleEndian.Uint32(buf[4:8]))
	bodyLen := int(binary.LittleEndian.Uint32(buf[8:12]))
	if metaCount > maxMetaEntries {
		return nil, &EtpError{Kind: ErrProtocol, Message: "response meta count exceeds limit"}
	}
	cur := respHeaderLen
	meta := make([]metaPair, 0, metaCount)
	for i := 0; i < metaCount; i++ {
		if cur+6 > len(buf) {
			return nil, &EtpError{Kind: ErrProtocol, Message: "response meta header truncated"}
		}
		klen := int(binary.LittleEndian.Uint16(buf[cur : cur+2]))
		vlen := int(binary.LittleEndian.Uint32(buf[cur+2 : cur+6]))
		cur += 6
		if cur+klen+vlen > len(buf) {
			return nil, &EtpError{Kind: ErrProtocol, Message: "response meta payload truncated"}
		}
		k := bytes.Clone(buf[cur : cur+klen])
		v := bytes.Clone(buf[cur+klen : cur+klen+vlen])
		meta = append(meta, metaPair{key: k, val: v})
		cur += klen + vlen
	}
	if cur+bodyLen > len(buf) {
		return nil, &EtpError{Kind: ErrProtocol, Message: "response body truncated"}
	}
	return &rawResponse{
		status: status,
		flags:  flags,
		meta:   meta,
		body:   bytes.Clone(buf[cur : cur+bodyLen]),
	}, nil
}

func callETP(bindingIdx, verb, flags uint16, target []byte, meta []metaPair, body []byte, outCap int) (*rawResponse, error) {
	if outCap < 256 {
		outCap = 256
	}
	reqBytes := encodeRequest(verb, flags, target, meta, body)
	outBuf := make([]byte, outCap)
	rc := hostEtpCall(
		int32(bindingIdx),
		bytesPtr(reqBytes),
		int32(len(reqBytes)),
		bytesPtr(outBuf),
		int32(len(outBuf)),
	)
	if rc < 0 {
		switch rc {
		case hostErrInvalidBinding:
			return nil, &EtpError{Kind: ErrHost, Message: "invalid etp binding index"}
		case hostErrDisabled:
			return nil, &EtpError{Kind: ErrHost, Message: "etp calls disabled in this runtime"}
		case hostErrInvalidMemory:
			return nil, &EtpError{Kind: ErrHost, Message: "invalid guest memory span"}
		case hostErrMalformedRequest:
			return nil, &EtpError{Kind: ErrInvalidRequest, Message: "malformed request envelope"}
		case hostErrOutputTooSmall:
			return nil, &EtpError{Kind: ErrHost, Message: "etp response exceeded guest output buffer"}
		case hostErrBudgetExceeded:
			return nil, &EtpError{Kind: ErrBudgetExceeded, Message: "etp call budget exceeded (max 64 per request)"}
		default:
			return nil, &EtpError{Kind: ErrHost, Message: fmt.Sprintf("etp hostcall failed: %d", rc)}
		}
	}
	if int(rc) > len(outBuf) {
		return nil, &EtpError{Kind: ErrProtocol, Message: "host reported length beyond output buffer"}
	}
	return decodeResponse(outBuf[:rc])
}

func checkStatus(resp *rawResponse) error {
	switch resp.status {
	case statusOK:
		return nil
	case statusNotFound:
		return &EtpError{Kind: ErrNotFound, Message: "etp resource not found"}
	case statusInvalidRequest:
		return &EtpError{Kind: ErrInvalidRequest, Message: string(resp.body)}
	case statusPermissionDenied:
		return &EtpError{Kind: ErrBackend, Message: "permission denied: " + string(resp.body)}
	case statusTimeout:
		return &EtpError{Kind: ErrTimeout, Message: "etp call timed out"}
	case statusBackendError:
		return &EtpError{Kind: ErrBackend, Message: string(resp.body)}
	case statusUnavailable:
		return &EtpError{Kind: ErrUnavailable, Message: string(resp.body)}
	default:
		return &EtpError{Kind: ErrBackend, Message: fmt.Sprintf("status %d: %s", resp.status, string(resp.body))}
	}
}
