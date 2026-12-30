package lod

import (
	"bytes"
	"compress/zlib"
	"encoding/binary"
	"testing"
)

// buildArchive builds a tiny in-memory LOD with two entries: one stored raw
// and one zlib-compressed.
func buildArchive(t *testing.T, names []string, payloads [][]byte, compress []bool) []byte {
	t.Helper()
	hdr := make([]byte, 0x5c+32*len(names))
	copy(hdr[0:4], "LOD\x00")
	binary.LittleEndian.PutUint32(hdr[8:12], uint32(len(names)))
	dataOff := uint32(len(hdr))
	var body bytes.Buffer
	for i, n := range names {
		o := 0x5c + 32*i
		copy(hdr[o:o+16], n)
		full := uint32(len(payloads[i]))
		blob := payloads[i]
		comp := uint32(0)
		if compress[i] {
			var buf bytes.Buffer
			w := zlib.NewWriter(&buf)
			w.Write(payloads[i])
			w.Close()
			blob = buf.Bytes()
			comp = uint32(len(blob))
		}
		binary.LittleEndian.PutUint32(hdr[o+16:], dataOff)
		binary.LittleEndian.PutUint32(hdr[o+20:], full)
		binary.LittleEndian.PutUint32(hdr[o+28:], comp)
		body.Write(blob)
		dataOff += uint32(len(blob))
	}
	return append(hdr, body.Bytes()...)
}

func TestParseAndRead(t *testing.T) {
	names := []string{"A.DEF", "b.txt"}
	payloads := [][]byte{[]byte("stored-payload"), []byte("compressed-payload-payload-payload")}
	raw := buildArchive(t, names, payloads, []bool{false, true})
	a, err := Parse(raw)
	if err != nil {
		t.Fatal(err)
	}
	if len(a.Entries()) != 2 {
		t.Fatalf("entries = %d, want 2", len(a.Entries()))
	}
	for i, n := range names {
		got, err := a.Read(n)
		if err != nil {
			t.Fatalf("Read(%q): %v", n, err)
		}
		if !bytes.Equal(got, payloads[i]) {
			t.Fatalf("Read(%q) = %q, want %q", n, got, payloads[i])
		}
	}
	// case-insensitive lookup
	if _, ok := a.Find("a.def"); !ok {
		t.Fatal("case-insensitive Find failed")
	}
	if _, err := a.Read("missing"); err == nil {
		t.Fatal("Read(missing) should fail")
	}
}

func TestParseTooShort(t *testing.T) {
	if _, err := Parse([]byte("short")); err == nil {
		t.Fatal("expected error on short input")
	}
}
