package def

import (
	"encoding/binary"
	"testing"
)

// makeDef builds a synthetic DEF with one group holding one frame encoded in
// the requested pixel format. The frame is 4x2 with the pattern:
//
//	row0: 1 2 3 0
//	row1: 4 4 5 0
type frameSpec struct {
	format uint32
	build  func(pixelBase []byte) []byte
}

func makeDef(t *testing.T, spec frameSpec) []byte {
	t.Helper()
	const fullW, fullH, w, h = 8, 8, 4, 2
	want := []byte{1, 2, 3, 0, 4, 4, 5, 0}
	_ = want
	// Header: type, w, h, groups=1, palette 256*3
	hdr := make([]byte, 16+256*3)
	binary.LittleEndian.PutUint32(hdr[0:], 0x42)
	binary.LittleEndian.PutUint32(hdr[4:], fullW)
	binary.LittleEndian.PutUint32(hdr[8:], fullH)
	binary.LittleEndian.PutUint32(hdr[12:], 1)
	// palette[i] = (i, i, i)
	for i := 0; i < 256; i++ {
		hdr[16+i*3] = byte(i)
		hdr[16+i*3+1] = byte(i)
		hdr[16+i*3+2] = byte(i)
	}
	// We need to know the frame offset before writing the group table, so
	// assemble: group table (fixed size) then frame.
	groupSize := 16 + 13 + 4
	frameOff := uint32(len(hdr) + groupSize)
	grp := make([]byte, 0, groupSize)
	b4 := func(v uint32) []byte { x := make([]byte, 4); binary.LittleEndian.PutUint32(x, v); return x }
	grp = append(grp, b4(0)...)           // group ID 0
	grp = append(grp, b4(1)...)           // 1 frame
	grp = append(grp, make([]byte, 8)...) // unknown
	nm := make([]byte, 13)
	copy(nm, "f0.pcx")
	grp = append(grp, nm...)
	grp = append(grp, b4(frameOff)...)

	// Frame descriptor: 8 uint32
	desc := make([]byte, 32)
	binary.LittleEndian.PutUint32(desc[0:4], 0) // size
	binary.LittleEndian.PutUint32(desc[4:8], spec.format)
	binary.LittleEndian.PutUint32(desc[8:12], fullW)
	binary.LittleEndian.PutUint32(desc[12:16], fullH)
	binary.LittleEndian.PutUint32(desc[16:20], w)
	binary.LittleEndian.PutUint32(desc[20:24], h)
	binary.LittleEndian.PutUint32(desc[24:28], 2) // left
	binary.LittleEndian.PutUint32(desc[28:32], 3) // top
	pix := spec.build(nil)
	return append(append(append(hdr, grp...), desc...), pix...)
}

func wantPattern() []byte { return []byte{1, 2, 3, 0, 4, 4, 5, 0} }

func buildFmt0(_ []byte) []byte { return wantPattern() }

// fmt1: per-row u32 offsets relative to pixel base (after the row table), then
// segments: type 0xFF raw (len+1), else fill.
func buildFmt1(_ []byte) []byte {
	// rows: row0: raw [1,2,3,0] (FF,3,1,2,3,0); row1: FF,1,4,4 ; fill 5 ; raw 0
	row0 := []byte{0xFF, 3, 1, 2, 3, 0}
	row1 := []byte{0xFF, 1, 4, 4, 5, 0, 0xFF, 0, 0}
	table := make([]byte, 8)
	binary.LittleEndian.PutUint32(table[0:], 8)
	binary.LittleEndian.PutUint32(table[4:], 8+uint32(len(row0)))
	return append(append(table, row0...), row1...)
}

// fmt2: uint16 offset at pixel base to row data; segments: code=seg>>5,
// len=(seg&31)+1; code 7 = raw.
func buildFmt2(_ []byte) []byte {
	// offset table: 2 bytes pointing at 2
	seg := []byte{}
	// row0: raw 4 bytes [1,2,3,0] -> code7, len4 => (7<<5)+3 = 0xE3
	seg = append(seg, 0xE3, 1, 2, 3, 0)
	// row1: fill 2 of 4 -> code4,len2 => (4<<5)+1 = 0x81; fill 5 len1 -> (5<<5)+0=0xA0; fill 0 len1 -> 0x00
	seg = append(seg, 0x81, 0xA0, 0x00)
	out := make([]byte, 2)
	binary.LittleEndian.PutUint16(out, 2)
	return append(out, seg...)
}

// fmt3: per-row, per-32px-chunk uint16 offset table (h * (w/32) — here w=4 <32
// so chunks = 1 per row), then fmt2-style segments per row.
func buildFmt3(_ []byte) []byte {
	row0 := []byte{0xE3, 1, 2, 3, 0}
	row1 := []byte{0x81, 0xA0, 0x00}
	table := make([]byte, 4) // 2 rows * 1 chunk * 2 bytes
	binary.LittleEndian.PutUint16(table[0:], 4)
	binary.LittleEndian.PutUint16(table[2:], 4+uint16(len(row0)))
	return append(append(table, row0...), row1...)
}

func TestDecodeAllFormats(t *testing.T) {
	cases := []frameSpec{
		{0, buildFmt0}, {1, buildFmt1}, {2, buildFmt2}, {3, buildFmt3},
	}
	for _, c := range cases {
		raw := makeDef(t, c)
		f, err := Parse(raw)
		if err != nil {
			t.Fatalf("fmt %d parse: %v", c.format, err)
		}
		fr, err := f.DecodeFrame(0, 0)
		if err != nil {
			t.Fatalf("fmt %d decode: %v", c.format, err)
		}
		if fr.W != 4 || fr.H != 2 {
			t.Fatalf("fmt %d dims = %dx%d", c.format, fr.W, fr.H)
		}
		got := string(fr.Pixels)
		if got != string(wantPattern()) {
			t.Fatalf("fmt %d pixels = %v, want %v", c.format, fr.Pixels, wantPattern())
		}
		if fr.Left != 2 || fr.Top != 3 {
			t.Fatalf("fmt %d margins = %d,%d", c.format, fr.Left, fr.Top)
		}
	}
}

func TestUnsupportedFormat(t *testing.T) {
	raw := makeDef(t, frameSpec{9, buildFmt0})
	f, err := Parse(raw)
	if err != nil {
		t.Fatal(err)
	}
	if _, err := f.DecodeFrame(0, 0); err == nil {
		t.Fatal("expected error for format 9")
	}
}
