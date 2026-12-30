package pal

import (
	"encoding/binary"
	"testing"
)

func TestParseRIFF(t *testing.T) {
	// RIFF header + "PAL " + "data" chunk: version 0x0300, count 256,
	// 256 4-byte records (r,g,b,0).
	data := make([]byte, 12+8+4+256*4)
	copy(data[0:], "RIFF")
	binary.LittleEndian.PutUint32(data[4:], uint32(len(data)-8))
	copy(data[8:], "PAL ")
	copy(data[12:], "data")
	binary.LittleEndian.PutUint32(data[16:], uint32(4+256*4))
	binary.LittleEndian.PutUint16(data[20:], 0x0300)
	binary.LittleEndian.PutUint16(data[22:], 256)
	for i := 0; i < 256; i++ {
		o := 24 + i*4
		data[o] = byte(i)
		data[o+1] = byte(255 - i)
		data[o+2] = 7
		data[o+3] = 0
	}
	p, err := ParseRIFF(data)
	if err != nil {
		t.Fatal(err)
	}
	if p[0] != [3]byte{0, 255, 7} || p[255] != [3]byte{255, 0, 7} {
		t.Fatalf("bad palette: p[0]=%v p[255]=%v", p[0], p[255])
	}
}

func TestParseRIFFRejectsGarbage(t *testing.T) {
	if _, err := ParseRIFF([]byte("RIFFxxxxJUNK")); err == nil {
		t.Fatal("expected error")
	}
}
