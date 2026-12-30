// Package pal parses RIFF PAL palette files (.PAL entries in H3bitmap.lod:
// game.pal, PLAYERS.PAL, font.pal).
//
// Measured layout: a Microsoft RIFF container — "RIFF" <size> "PAL " "data"
// <size> <uint16 version=0x0300> <uint16 entryCount=256> then entryCount
// 4-byte RGBX records (r, g, b, reserved).
package pal

import (
	"encoding/binary"
	"fmt"
)

// Palette is a 256-entry RGB palette.
type Palette [256][3]byte

// ParseRIFF parses a RIFF PAL byte slice.
func ParseRIFF(data []byte) (Palette, error) {
	var p Palette
	if len(data) < 12+8 || string(data[0:4]) != "RIFF" || string(data[8:12]) != "PAL " {
		return p, fmt.Errorf("pal: not a RIFF PAL file")
	}
	it := 12
	for it+8 <= len(data) {
		id := string(data[it : it+4])
		sz := int(binary.LittleEndian.Uint32(data[it+4:]))
		body := it + 8
		if id == "data" {
			if body+4 > len(data) || body+sz > len(data) {
				return p, fmt.Errorf("pal: truncated data chunk")
			}
			n := int(binary.LittleEndian.Uint16(data[body+2 : body+4]))
			if n > 256 {
				n = 256
			}
			for i := 0; i < n; i++ {
				o := body + 4 + i*4
				if o+3 > len(data) {
					return p, fmt.Errorf("pal: truncated entry %d", i)
				}
				p[i] = [3]byte{data[o], data[o+1], data[o+2]}
			}
			return p, nil
		}
		it = body + sz + (sz & 1)
	}
	return p, fmt.Errorf("pal: no data chunk")
}
