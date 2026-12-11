package velda

import (
	"encoding/json"
	"fmt"
	"strconv"
	"strings"
)

type Postgres struct {
	bindingIdx uint16
	outCap     int
}

func ConnectPostgres(etpID string) (*Postgres, error) {
	idx, err := connectBinding(etpID, "postgres")
	if err != nil {
		return nil, err
	}
	return &Postgres{bindingIdx: idx, outCap: defaultOutCap}, nil
}

func (p *Postgres) WithResponseCap(n int) *Postgres {
	if n < 256 {
		n = 256
	}
	return &Postgres{bindingIdx: p.bindingIdx, outCap: n}
}

type Row struct {
	cols map[string]*string
}

func (r *Row) Raw(col string) (string, bool) {
	v, ok := r.cols[col]
	if !ok || v == nil {
		return "", false
	}
	return *v, true
}

func (r *Row) String(col string) (string, error) {
	v, ok := r.Raw(col)
	if !ok {
		return "", &EtpError{Kind: ErrProtocol, Message: fmt.Sprintf("column '%s' is null", col)}
	}
	return v, nil
}

func (r *Row) Int64(col string) (int64, error) {
	v, err := r.String(col)
	if err != nil {
		return 0, err
	}
	n, perr := strconv.ParseInt(v, 10, 64)
	if perr != nil {
		return 0, &EtpError{Kind: ErrProtocol, Message: fmt.Sprintf("column '%s': invalid int64 '%s'", col, v)}
	}
	return n, nil
}

func (r *Row) Float64(col string) (float64, error) {
	v, err := r.String(col)
	if err != nil {
		return 0, err
	}
	f, perr := strconv.ParseFloat(v, 64)
	if perr != nil {
		return 0, &EtpError{Kind: ErrProtocol, Message: fmt.Sprintf("column '%s': invalid float64 '%s'", col, v)}
	}
	return f, nil
}

func (r *Row) Bool(col string) (bool, error) {
	v, err := r.String(col)
	if err != nil {
		return false, err
	}
	switch v {
	case "t", "true", "TRUE", "1":
		return true, nil
	case "f", "false", "FALSE", "0":
		return false, nil
	default:
		return false, &EtpError{Kind: ErrProtocol, Message: fmt.Sprintf("column '%s': invalid bool '%s'", col, v)}
	}
}

func encodeSQLParams(args []any) []metaPair {
	if len(args) == 0 {
		return nil
	}
	meta := make([]metaPair, len(args))
	for i, a := range args {
		meta[i] = metaPair{key: []byte("p"), val: []byte(fmt.Sprint(a))}
	}
	return meta
}

func (p *Postgres) Query(sql string, args ...any) ([]Row, error) {
	resp, err := callETP(p.bindingIdx, verbQuery, 0, []byte(sql), encodeSQLParams(args), nil, p.outCap)
	if err != nil {
		return nil, err
	}
	if err := checkStatus(resp); err != nil {
		return nil, err
	}
	return parsePGRows(resp.body)
}

func (p *Postgres) QueryOne(sql string, args ...any) (*Row, error) {
	rows, err := p.Query(sql, args...)
	if err != nil {
		return nil, err
	}
	if len(rows) == 0 {
		return nil, nil
	}
	return &rows[0], nil
}

func (p *Postgres) Exec(sql string, args ...any) (uint64, error) {
	resp, err := callETP(p.bindingIdx, verbExec, 0, []byte(sql), encodeSQLParams(args), nil, p.outCap)
	if err != nil {
		return 0, err
	}
	if err := checkStatus(resp); err != nil {
		return 0, err
	}
	if tag, ok := resp.metaStr("tag"); ok {
		parts := strings.Fields(tag)
		if len(parts) > 0 {
			if n, perr := strconv.ParseUint(parts[len(parts)-1], 10, 64); perr == nil {
				return n, nil
			}
		}
	}
	return 0, nil
}

func parsePGRows(body []byte) ([]Row, error) {
	if len(body) == 0 {
		return nil, nil
	}
	var raw []map[string]*string
	if err := json.Unmarshal(body, &raw); err != nil {
		return nil, &EtpError{Kind: ErrProtocol, Message: "invalid postgres rows json: " + err.Error()}
	}
	rows := make([]Row, len(raw))
	for i, m := range raw {
		rows[i] = Row{cols: m}
	}
	return rows, nil
}
