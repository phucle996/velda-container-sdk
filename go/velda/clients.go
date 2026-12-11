package velda

import (
	"encoding/json"
	"fmt"
	"strconv"
	"strings"
)

type Memcached struct {
	bindingIdx uint16
	outCap     int
}

func ConnectMemcached(etpID string) (*Memcached, error) {
	idx, err := connectBinding(etpID, "memcached")
	if err != nil {
		return nil, err
	}
	return &Memcached{bindingIdx: idx, outCap: defaultOutCap}, nil
}

func (m *Memcached) Get(key string) ([]byte, bool, error) {
	resp, err := callETP(m.bindingIdx, verbGet, 0, []byte(key), nil, nil, m.outCap)
	if err != nil {
		return nil, false, err
	}
	if resp.status == statusNotFound {
		return nil, false, nil
	}
	if err := checkStatus(resp); err != nil {
		return nil, false, err
	}
	return resp.body, true, nil
}

func (m *Memcached) Set(key string, val []byte) error {
	resp, err := callETP(m.bindingIdx, verbSet, 0, []byte(key), nil, val, 256)
	if err != nil {
		return err
	}
	return checkStatus(resp)
}

func (m *Memcached) SetEx(key string, val []byte, ttlSecs uint64) error {
	meta := []metaPair{{key: []byte("ttl"), val: []byte(strconv.FormatUint(ttlSecs, 10))}}
	resp, err := callETP(m.bindingIdx, verbSet, 0, []byte(key), meta, val, 256)
	if err != nil {
		return err
	}
	return checkStatus(resp)
}

func (m *Memcached) Del(key string) (bool, error) {
	resp, err := callETP(m.bindingIdx, verbDel, 0, []byte(key), nil, nil, 256)
	if err != nil {
		return false, err
	}
	if resp.status == statusNotFound {
		return false, nil
	}
	if err := checkStatus(resp); err != nil {
		return false, err
	}
	return true, nil
}

type ClickHouse struct {
	bindingIdx uint16
	outCap     int
}

func ConnectClickHouse(etpID string) (*ClickHouse, error) {
	idx, err := connectBinding(etpID, "clickhouse")
	if err != nil {
		return nil, err
	}
	return &ClickHouse{bindingIdx: idx, outCap: defaultOutCap}, nil
}

func (c *ClickHouse) Query(sql string) ([]byte, error) {
	resp, err := callETP(c.bindingIdx, verbQuery, 0, nil, nil, []byte(sql), c.outCap)
	if err != nil {
		return nil, err
	}
	if resp.status >= 200 && resp.status < 300 {
		return resp.body, nil
	}
	if resp.status >= 100 {
		return nil, &EtpError{Kind: ErrBackend, Message: fmt.Sprintf("clickhouse http %d: %s", resp.status, string(resp.body))}
	}
	if err := checkStatus(resp); err != nil {
		return nil, err
	}
	return resp.body, nil
}

func (c *ClickHouse) Exec(sql string) error {
	resp, err := callETP(c.bindingIdx, verbExec, 0, nil, nil, []byte(sql), 4096)
	if err != nil {
		return err
	}
	if resp.status >= 200 && resp.status < 300 {
		return nil
	}
	if resp.status >= 100 {
		return &EtpError{Kind: ErrBackend, Message: fmt.Sprintf("clickhouse http %d: %s", resp.status, string(resp.body))}
	}
	return checkStatus(resp)
}

type Nats struct {
	bindingIdx uint16
}

func ConnectNats(etpID string) (*Nats, error) {
	idx, err := connectBinding(etpID, "nats")
	if err != nil {
		return nil, err
	}
	return &Nats{bindingIdx: idx}, nil
}

func (n *Nats) Publish(subject string, payload []byte) error {
	resp, err := callETP(n.bindingIdx, verbPublish, 0, []byte(subject), nil, payload, 256)
	if err != nil {
		return err
	}
	return checkStatus(resp)
}

type HttpFaas struct {
	bindingIdx uint16
	outCap     int
}

func ConnectHttpFaas(etpID string) (*HttpFaas, error) {
	idx, err := connectBinding(etpID, "http_faas")
	if err != nil {
		return nil, err
	}
	return &HttpFaas{bindingIdx: idx, outCap: defaultOutCap}, nil
}

func (h *HttpFaas) Get(path string) *HttpCall    { return newHTTPCall(h.bindingIdx, verbHTTPGet, path, h.outCap) }
func (h *HttpFaas) Post(path string) *HttpCall   { return newHTTPCall(h.bindingIdx, verbHTTPPost, path, h.outCap) }
func (h *HttpFaas) Put(path string) *HttpCall    { return newHTTPCall(h.bindingIdx, verbHTTPPut, path, h.outCap) }
func (h *HttpFaas) Delete(path string) *HttpCall { return newHTTPCall(h.bindingIdx, verbHTTPDelete, path, h.outCap) }
func (h *HttpFaas) Patch(path string) *HttpCall  { return newHTTPCall(h.bindingIdx, verbHTTPPatch, path, h.outCap) }
func (h *HttpFaas) Invoke(path string) *HttpCall { return newHTTPCall(h.bindingIdx, verbInvoke, path, h.outCap) }

type Vault struct {
	bindingIdx uint16
	outCap     int
}

func ConnectVault(etpID string) (*Vault, error) {
	idx, err := connectBinding(etpID, "vault")
	if err != nil {
		return nil, err
	}
	return &Vault{bindingIdx: idx, outCap: defaultOutCap}, nil
}

func (v *Vault) Get(path string) *HttpCall    { return newHTTPCall(v.bindingIdx, verbHTTPGet, path, v.outCap) }
func (v *Vault) Post(path string) *HttpCall   { return newHTTPCall(v.bindingIdx, verbHTTPPost, path, v.outCap) }
func (v *Vault) Put(path string) *HttpCall    { return newHTTPCall(v.bindingIdx, verbHTTPPut, path, v.outCap) }
func (v *Vault) Delete(path string) *HttpCall { return newHTTPCall(v.bindingIdx, verbHTTPDelete, path, v.outCap) }

type HttpCall struct {
	bindingIdx uint16
	verb       uint16
	path       string
	headers    []metaPair
	body       []byte
	outCap     int
}

func newHTTPCall(bindingIdx, verb uint16, path string, outCap int) *HttpCall {
	return &HttpCall{bindingIdx: bindingIdx, verb: verb, path: path, outCap: outCap}
}

func (c *HttpCall) Header(name, value string) *HttpCall {
	c.headers = append(c.headers, metaPair{key: []byte(name), val: []byte(value)})
	return c
}

func (c *HttpCall) Body(b []byte) *HttpCall {
	c.body = b
	return c
}

func (c *HttpCall) JSON(v any) (*HttpCall, error) {
	b, err := json.Marshal(v)
	if err != nil {
		return nil, &EtpError{Kind: ErrInvalidRequest, Message: "json encode: " + err.Error()}
	}
	c.body = b
	c.headers = append(c.headers, metaPair{key: []byte("content-type"), val: []byte("application/json")})
	return c, nil
}

func (c *HttpCall) ResponseCap(n int) *HttpCall {
	if n < 256 {
		n = 256
	}
	c.outCap = n
	return c
}

type HttpReply struct {
	Status  uint16
	Headers [][2]string
	Body    []byte
}

func (r *HttpReply) Header(name string) (string, bool) {
	for _, kv := range r.Headers {
		if strings.EqualFold(kv[0], name) {
			return kv[1], true
		}
	}
	return "", false
}

func (r *HttpReply) DecodeJSON(dst any) error {
	return json.Unmarshal(r.Body, dst)
}

func (c *HttpCall) Send() (*HttpReply, error) {
	resp, err := callETP(c.bindingIdx, c.verb, 0, []byte(c.path), c.headers, c.body, c.outCap)
	if err != nil {
		return nil, err
	}
	// QUIRK: velda-etp returns HTTP status codes (>= 100) directly in resp.status.
	if resp.status < 100 {
		if err := checkStatus(resp); err != nil {
			return nil, err
		}
	}
	hdrs := make([][2]string, len(resp.meta))
	for i, m := range resp.meta {
		hdrs[i] = [2]string{string(m.key), string(m.val)}
	}
	return &HttpReply{
		Status:  resp.status,
		Headers: hdrs,
		Body:    resp.body,
	}, nil
}
