package velda

import (
	"strconv"
	"strings"
)

type resp2Client struct {
	bindingIdx uint16
	outCap     int
}

func (c resp2Client) get(key string) ([]byte, bool, error) {
	resp, err := callETP(c.bindingIdx, verbGet, 0, []byte(key), nil, nil, c.outCap)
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

func (c resp2Client) set(key string, val []byte) error {
	resp, err := callETP(c.bindingIdx, verbSet, 0, []byte(key), nil, val, 256)
	if err != nil {
		return err
	}
	return checkStatus(resp)
}

func (c resp2Client) setEx(key string, val []byte, ttlSecs uint64) error {
	meta := []metaPair{{key: []byte("ttl"), val: []byte(strconv.FormatUint(ttlSecs, 10))}}
	resp, err := callETP(c.bindingIdx, verbSet, 0, []byte(key), meta, val, 256)
	if err != nil {
		return err
	}
	return checkStatus(resp)
}

func (c resp2Client) del(key string) (int64, error) {
	resp, err := callETP(c.bindingIdx, verbDel, 0, []byte(key), nil, nil, 256)
	if err != nil {
		return 0, err
	}
	if err := checkStatus(resp); err != nil {
		return 0, err
	}
	return parseInt64Body(resp.body)
}

func (c resp2Client) incr(key string) (int64, error) {
	resp, err := callETP(c.bindingIdx, verbIncr, 0, []byte(key), nil, nil, 256)
	if err != nil {
		return 0, err
	}
	if err := checkStatus(resp); err != nil {
		return 0, err
	}
	return parseInt64Body(resp.body)
}

func (c resp2Client) incrBy(key string, delta int64) (int64, error) {
	resp, err := callETP(c.bindingIdx, verbIncr, 0, []byte(key), nil, []byte(strconv.FormatInt(delta, 10)), 256)
	if err != nil {
		return 0, err
	}
	if err := checkStatus(resp); err != nil {
		return 0, err
	}
	return parseInt64Body(resp.body)
}

func (c resp2Client) expire(key string, ttlSecs uint64) (bool, error) {
	resp, err := callETP(c.bindingIdx, verbExpire, 0, []byte(key), nil, []byte(strconv.FormatUint(ttlSecs, 10)), 256)
	if err != nil {
		return false, err
	}
	if err := checkStatus(resp); err != nil {
		return false, err
	}
	n, err := parseInt64Body(resp.body)
	return n == 1, err
}

func (c resp2Client) hget(key, field string) ([]byte, bool, error) {
	meta := []metaPair{{key: []byte("field"), val: []byte(field)}}
	resp, err := callETP(c.bindingIdx, verbHGet, 0, []byte(key), meta, nil, c.outCap)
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

func (c resp2Client) hset(key, field string, val []byte) (int64, error) {
	meta := []metaPair{{key: []byte("field"), val: []byte(field)}}
	resp, err := callETP(c.bindingIdx, verbHSet, 0, []byte(key), meta, val, 256)
	if err != nil {
		return 0, err
	}
	if err := checkStatus(resp); err != nil {
		return 0, err
	}
	return parseInt64Body(resp.body)
}

func (c resp2Client) raw(cmd string, args ...[]byte) ([]byte, bool, error) {
	meta := make([]metaPair, len(args))
	for i, a := range args {
		meta[i] = metaPair{key: []byte("a"), val: a}
	}
	resp, err := callETP(c.bindingIdx, verbRaw, 0, []byte(cmd), meta, nil, c.outCap)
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

func parseInt64Body(body []byte) (int64, error) {
	n, err := strconv.ParseInt(strings.TrimSpace(string(body)), 10, 64)
	if err != nil {
		return 0, &EtpError{Kind: ErrProtocol, Message: "expected integer reply"}
	}
	return n, nil
}

type Redis struct{ c resp2Client }
type Valkey struct{ c resp2Client }
type Dragonfly struct{ c resp2Client }
type AwsElastiCache struct{ c resp2Client }
type GcpMemorystore struct{ c resp2Client }

func ConnectRedis(etpID string) (*Redis, error) {
	idx, err := connectBinding(etpID, "redis")
	if err != nil {
		return nil, err
	}
	return &Redis{c: resp2Client{bindingIdx: idx, outCap: defaultOutCap}}, nil
}

func ConnectValkey(etpID string) (*Valkey, error) {
	idx, err := connectBinding(etpID, "valkey")
	if err != nil {
		return nil, err
	}
	return &Valkey{c: resp2Client{bindingIdx: idx, outCap: defaultOutCap}}, nil
}

func ConnectDragonfly(etpID string) (*Dragonfly, error) {
	idx, err := connectBinding(etpID, "dragonfly")
	if err != nil {
		return nil, err
	}
	return &Dragonfly{c: resp2Client{bindingIdx: idx, outCap: defaultOutCap}}, nil
}

func ConnectAwsElastiCache(etpID string) (*AwsElastiCache, error) {
	idx, err := connectBinding(etpID, "aws_elasticache")
	if err != nil {
		return nil, err
	}
	return &AwsElastiCache{c: resp2Client{bindingIdx: idx, outCap: defaultOutCap}}, nil
}

func ConnectGcpMemorystore(etpID string) (*GcpMemorystore, error) {
	idx, err := connectBinding(etpID, "gcp_memorystore")
	if err != nil {
		return nil, err
	}
	return &GcpMemorystore{c: resp2Client{bindingIdx: idx, outCap: defaultOutCap}}, nil
}

func (r *Redis) Get(key string) ([]byte, bool, error)                     { return r.c.get(key) }
func (r *Redis) Set(key string, val []byte) error                         { return r.c.set(key, val) }
func (r *Redis) SetEx(key string, val []byte, ttl uint64) error           { return r.c.setEx(key, val, ttl) }
func (r *Redis) Del(key string) (int64, error)                            { return r.c.del(key) }
func (r *Redis) Incr(key string) (int64, error)                           { return r.c.incr(key) }
func (r *Redis) IncrBy(key string, delta int64) (int64, error)            { return r.c.incrBy(key, delta) }
func (r *Redis) Expire(key string, ttl uint64) (bool, error)              { return r.c.expire(key, ttl) }
func (r *Redis) HGet(key, field string) ([]byte, bool, error)             { return r.c.hget(key, field) }
func (r *Redis) HSet(key, field string, val []byte) (int64, error)        { return r.c.hset(key, field, val) }
func (r *Redis) Raw(cmd string, args ...[]byte) ([]byte, bool, error)     { return r.c.raw(cmd, args...) }

func (r *Valkey) Get(key string) ([]byte, bool, error)                    { return r.c.get(key) }
func (r *Valkey) Set(key string, val []byte) error                        { return r.c.set(key, val) }
func (r *Valkey) SetEx(key string, val []byte, ttl uint64) error          { return r.c.setEx(key, val, ttl) }
func (r *Valkey) Del(key string) (int64, error)                           { return r.c.del(key) }
func (r *Valkey) Incr(key string) (int64, error)                          { return r.c.incr(key) }
func (r *Valkey) IncrBy(key string, delta int64) (int64, error)           { return r.c.incrBy(key, delta) }
func (r *Valkey) Expire(key string, ttl uint64) (bool, error)             { return r.c.expire(key, ttl) }
func (r *Valkey) HGet(key, field string) ([]byte, bool, error)            { return r.c.hget(key, field) }
func (r *Valkey) HSet(key, field string, val []byte) (int64, error)       { return r.c.hset(key, field, val) }
func (r *Valkey) Raw(cmd string, args ...[]byte) ([]byte, bool, error)    { return r.c.raw(cmd, args...) }

func (r *Dragonfly) Get(key string) ([]byte, bool, error)                 { return r.c.get(key) }
func (r *Dragonfly) Set(key string, val []byte) error                     { return r.c.set(key, val) }
func (r *Dragonfly) SetEx(key string, val []byte, ttl uint64) error       { return r.c.setEx(key, val, ttl) }
func (r *Dragonfly) Del(key string) (int64, error)                        { return r.c.del(key) }
func (r *Dragonfly) Incr(key string) (int64, error)                       { return r.c.incr(key) }
func (r *Dragonfly) IncrBy(key string, delta int64) (int64, error)        { return r.c.incrBy(key, delta) }
func (r *Dragonfly) Expire(key string, ttl uint64) (bool, error)          { return r.c.expire(key, ttl) }
func (r *Dragonfly) HGet(key, field string) ([]byte, bool, error)         { return r.c.hget(key, field) }
func (r *Dragonfly) HSet(key, field string, val []byte) (int64, error)    { return r.c.hset(key, field, val) }
func (r *Dragonfly) Raw(cmd string, args ...[]byte) ([]byte, bool, error) { return r.c.raw(cmd, args...) }

func (r *AwsElastiCache) Get(key string) ([]byte, bool, error)                 { return r.c.get(key) }
func (r *AwsElastiCache) Set(key string, val []byte) error                     { return r.c.set(key, val) }
func (r *AwsElastiCache) SetEx(key string, val []byte, ttl uint64) error       { return r.c.setEx(key, val, ttl) }
func (r *AwsElastiCache) Del(key string) (int64, error)                        { return r.c.del(key) }
func (r *AwsElastiCache) Incr(key string) (int64, error)                       { return r.c.incr(key) }
func (r *AwsElastiCache) IncrBy(key string, delta int64) (int64, error)        { return r.c.incrBy(key, delta) }
func (r *AwsElastiCache) Expire(key string, ttl uint64) (bool, error)          { return r.c.expire(key, ttl) }
func (r *AwsElastiCache) HGet(key, field string) ([]byte, bool, error)         { return r.c.hget(key, field) }
func (r *AwsElastiCache) HSet(key, field string, val []byte) (int64, error)    { return r.c.hset(key, field, val) }
func (r *AwsElastiCache) Raw(cmd string, args ...[]byte) ([]byte, bool, error) { return r.c.raw(cmd, args...) }

func (r *GcpMemorystore) Get(key string) ([]byte, bool, error)                 { return r.c.get(key) }
func (r *GcpMemorystore) Set(key string, val []byte) error                     { return r.c.set(key, val) }
func (r *GcpMemorystore) SetEx(key string, val []byte, ttl uint64) error       { return r.c.setEx(key, val, ttl) }
func (r *GcpMemorystore) Del(key string) (int64, error)                        { return r.c.del(key) }
func (r *GcpMemorystore) Incr(key string) (int64, error)                       { return r.c.incr(key) }
func (r *GcpMemorystore) IncrBy(key string, delta int64) (int64, error)        { return r.c.incrBy(key, delta) }
func (r *GcpMemorystore) Expire(key string, ttl uint64) (bool, error)          { return r.c.expire(key, ttl) }
func (r *GcpMemorystore) HGet(key, field string) ([]byte, bool, error)         { return r.c.hget(key, field) }
func (r *GcpMemorystore) HSet(key, field string, val []byte) (int64, error)    { return r.c.hset(key, field, val) }
func (r *GcpMemorystore) Raw(cmd string, args ...[]byte) ([]byte, bool, error) { return r.c.raw(cmd, args...) }
