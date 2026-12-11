package velda

import (
	"encoding/binary"
	"encoding/json"
	"fmt"
)

type Phase uint32

const (
	PhasePreRoute     Phase = 0
	PhasePreUpstream  Phase = 1
	PhasePostResponse Phase = 2
)

type Method uint32

const (
	MethodUnknown Method = 0
	MethodGet     Method = 1
	MethodPost    Method = 2
	MethodPut     Method = 3
	MethodDelete  Method = 4
	MethodHead    Method = 5
	MethodOptions Method = 6
	MethodPatch   Method = 7
)

func (m Method) String() string {
	switch m {
	case MethodGet:
		return "GET"
	case MethodPost:
		return "POST"
	case MethodPut:
		return "PUT"
	case MethodDelete:
		return "DELETE"
	case MethodHead:
		return "HEAD"
	case MethodOptions:
		return "OPTIONS"
	case MethodPatch:
		return "PATCH"
	default:
		return "UNKNOWN"
	}
}

type Request struct {
	ctx *ctxHeader
}

func (r *Request) Phase() Phase   { return Phase(r.ctx.phase) }
func (r *Request) Method() Method { return Method(r.ctx.method) }
func (r *Request) Status() uint16 { return uint16(r.ctx.status) }
func (r *Request) Path() string   { return string(ptrBytes(r.ctx.pathPtr, r.ctx.pathLen)) }
func (r *Request) Query() string  { return string(ptrBytes(r.ctx.queryPtr, r.ctx.queryLen)) }
func (r *Request) ClientIP() string {
	return string(ptrBytes(r.ctx.clientIPPtr, r.ctx.clientIPLen))
}
func (r *Request) Body() []byte { return ptrBytes(r.ctx.bodyPtr, r.ctx.bodyLen) }

func (r *Request) DecodeJSON(dst any) error {
	return json.Unmarshal(r.Body(), dst)
}

func (r *Request) Env(key string) (string, bool) {
	return lookupBakedEnv(ptrBytes(r.ctx.envBufPtr, r.ctx.envBufLen), key)
}

func (r *Request) EnvOr(key, fallback string) string {
	if v, ok := r.Env(key); ok {
		return v
	}
	return fallback
}

func (r *Request) Header(name string) (string, bool) {
	if r.ctx.headerBufPtr != 0 && r.ctx.headerBufLen > 0 {
		return lookupClonedHeader(ptrBytes(r.ctx.headerBufPtr, r.ctx.headerBufLen), name)
	}
	nb := []byte(name)
	var out [4096]byte
	n := hostHeaderGet(bytesPtr(nb), int32(len(nb)), bytesPtr(out[:]), int32(len(out)))
	if n < 0 {
		return "", false
	}
	return string(out[:n]), true
}

func (r *Request) SetHeader(name, value string) {
	kb := []byte(name)
	vb := []byte(value)
	if r.ctx.headerBufPtr != 0 {
		var hdr [5]byte
		hdr[0] = opHeaderSet
		binary.LittleEndian.PutUint16(hdr[1:3], uint16(len(kb)))
		binary.LittleEndian.PutUint16(hdr[3:5], uint16(len(vb)))
		appendMutBytes(hdr[:], kb, vb)
		return
	}
	hostHeaderSet(bytesPtr(kb), int32(len(kb)), bytesPtr(vb), int32(len(vb)))
}

func (r *Request) DelHeader(name string) {
	kb := []byte(name)
	if r.ctx.headerBufPtr != 0 {
		var hdr [3]byte
		hdr[0] = opHeaderDel
		binary.LittleEndian.PutUint16(hdr[1:3], uint16(len(kb)))
		appendMutBytes(hdr[:], kb)
		return
	}
	hostHeaderDel(bytesPtr(kb), int32(len(kb)))
}

func (r *Request) SetBody(body []byte) {
	var hdr [5]byte
	hdr[0] = opBodySet
	binary.LittleEndian.PutUint32(hdr[1:5], uint32(len(body)))
	appendMutBytes(hdr[:], body)
}

func (r *Request) SetStatus(status uint16) {
	var hdr [3]byte
	hdr[0] = opSetStatus
	binary.LittleEndian.PutUint16(hdr[1:3], status)
	appendMutBytes(hdr[:])
}

func Env(key string) (string, bool) {
	if activeCtx == nil {
		return "", false
	}
	return lookupBakedEnv(ptrBytes(activeCtx.envBufPtr, activeCtx.envBufLen), key)
}

func Log(msg string) {
	writeLogLine([]byte(msg))
}

func Logf(format string, args ...any) {
	writeLogLine([]byte(fmt.Sprintf(format, args...)))
}

type Response struct {
	Status uint16
	Body   []byte
}

func Bytes(status uint16, body []byte) Response {
	return Response{Status: status, Body: body}
}

func Text(status uint16, msg string) Response {
	return Response{Status: status, Body: []byte(msg)}
}

func OK(msg string) Response {
	return Text(200, msg)
}

func JSON(status uint16, v any) Response {
	b, err := json.Marshal(v)
	if err != nil {
		return Text(500, `{"error":"json encode failed"}`)
	}
	return Response{Status: status, Body: b}
}

func ErrResponse(err error) Response {
	status := uint16(500)
	if ee, ok := err.(*EtpError); ok {
		status = ee.HTTPStatus()
	}
	return JSON(status, map[string]string{"error": err.Error()})
}

type ActionKind uint8

const (
	ActionContinue ActionKind = 0
	ActionRespond  ActionKind = 1
	ActionReject   ActionKind = 2
)

type Action struct {
	Kind     ActionKind
	Response Response
	Status   uint16
	Message  []byte
}

func Continue() Action {
	return Action{Kind: ActionContinue}
}

func Respond(resp Response) Action {
	return Action{Kind: ActionRespond, Response: resp}
}

func Reject(status uint16, msg string) Action {
	return Action{Kind: ActionReject, Status: status, Message: []byte(msg)}
}

func writeResponse(resp Response) int32 {
	var hdr [7]byte
	hdr[0] = opRespond
	binary.LittleEndian.PutUint16(hdr[1:3], resp.Status)
	binary.LittleEndian.PutUint32(hdr[3:7], uint32(len(resp.Body)))
	appendMutBytes(hdr[:], resp.Body)
	return actionRespond
}

func writeAction(act Action) int32 {
	switch act.Kind {
	case ActionContinue:
		return actionContinue
	case ActionRespond:
		return writeResponse(act.Response)
	case ActionReject:
		var hdr [7]byte
		hdr[0] = opReject
		binary.LittleEndian.PutUint16(hdr[1:3], act.Status)
		binary.LittleEndian.PutUint32(hdr[3:7], uint32(len(act.Message)))
		appendMutBytes(hdr[:], act.Message)
		return actionReject
	default:
		return actionContinue
	}
}
