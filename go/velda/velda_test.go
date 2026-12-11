package velda

import (
	"encoding/binary"
	"testing"
)

func TestEnvelopeRoundtrip(t *testing.T) {
	req := encodeRequest(verbSet, 0, []byte("k1"), []metaPair{{key: []byte("ttl"), val: []byte("60")}}, []byte("val"))
	if binary.LittleEndian.Uint16(req[0:2]) != verbSet {
		t.Fatalf("verb mismatch")
	}
	if binary.LittleEndian.Uint32(req[4:8]) != 2 {
		t.Fatalf("target_len mismatch")
	}

	buf := make([]byte, 0, 32)
	buf = binary.LittleEndian.AppendUint16(buf, statusOK)
	buf = binary.LittleEndian.AppendUint16(buf, 0)
	buf = binary.LittleEndian.AppendUint32(buf, 1)
	buf = binary.LittleEndian.AppendUint32(buf, 2)
	buf = binary.LittleEndian.AppendUint16(buf, 3)
	buf = binary.LittleEndian.AppendUint32(buf, 2)
	buf = append(buf, "tagokhi"...)

	resp, err := decodeResponse(buf)
	if err != nil {
		t.Fatal(err)
	}
	if v, ok := resp.metaStr("tag"); !ok || v != "ok" {
		t.Fatalf("unexpected meta: %q %v", v, ok)
	}
	if string(resp.body) != "hi" {
		t.Fatalf("unexpected body: %q", string(resp.body))
	}
}

func TestParsePGRows(t *testing.T) {
	rows, err := parsePGRows([]byte(`[{"id":"7","name":"bob","active":"t","note":null}]`))
	if err != nil {
		t.Fatal(err)
	}
	if len(rows) != 1 {
		t.Fatalf("expected 1 row")
	}
	if id, err := rows[0].Int64("id"); err != nil || id != 7 {
		t.Fatalf("id=%d err=%v", id, err)
	}
	if active, err := rows[0].Bool("active"); err != nil || !active {
		t.Fatalf("active=%v err=%v", active, err)
	}
	if _, ok := rows[0].Raw("note"); ok {
		t.Fatalf("expected null note")
	}
}
