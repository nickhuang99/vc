// Package pcx is a clean-room decoder for HoMM3 "PCX" images.
//
// HoMM3 does NOT use real PCX: the file is a 12-byte header followed by
// uncompressed pixels (format description in devdoc/dependency-research.md §2):
//
//	0x00 4 uint32 payload size = w*h (8bpp indexed) or w*h*3 (24bpp)
//	0x04 4 uint32 width
//	0x08 4 uint32 height
//	0x0c    pixels, row-major, no padding
//	         8bpp:  w*h palette indices; last 256*3 bytes of the file are the
//	                RGB palette (index 0 = magenta 255,0,255 = transparent)
//	         24bpp: w*h*3 bytes in B,G,R order
package pcx

import (
	"encoding/binary"
	"errors"
	"fmt"
	"image"
	"image/color"
)

// ErrNotPCX is returned when the header does not satisfy the H3 PCX invariant.
var ErrNotPCX = errors.New("pcx: header size does not equal w*h or w*h*3")

// Image is a decoded H3 PCX.
type Image struct {
	W, H    int
	BPP     int // 8 or 24
	Pix     []byte
	Palette [256][3]byte // 8bpp only
}

// IsPCX reports whether the header satisfies the H3 PCX size invariant.
func IsPCX(data []byte) bool {
	if len(data) < 12 {
		return false
	}
	sz := binary.LittleEndian.Uint32(data[0:4])
	w := binary.LittleEndian.Uint32(data[4:8])
	h := binary.LittleEndian.Uint32(data[8:12])
	return uint64(sz) == uint64(w)*uint64(h) || uint64(sz) == uint64(w)*uint64(h)*3
}

// Parse decodes an H3 PCX.
func Parse(data []byte) (*Image, error) {
	if len(data) < 12 {
		return nil, fmt.Errorf("pcx: file too short (%d bytes)", len(data))
	}
	sz := binary.LittleEndian.Uint32(data[0:4])
	w := int(binary.LittleEndian.Uint32(data[4:8]))
	h := int(binary.LittleEndian.Uint32(data[8:12]))
	if w <= 0 || h <= 0 {
		return nil, fmt.Errorf("pcx: bad dimensions %dx%d", w, h)
	}
	im := &Image{W: w, H: h}
	switch uint64(sz) {
	case uint64(w) * uint64(h):
		im.BPP = 8
		if 12+w*h > len(data) {
			return nil, fmt.Errorf("pcx: pixel data truncated")
		}
		im.Pix = append([]byte(nil), data[12:12+w*h]...)
		if len(data) < 12+w*h+256*3 {
			return nil, fmt.Errorf("pcx: palette truncated")
		}
		it := len(data) - 256*3
		for i := 0; i < 256; i++ {
			im.Palette[i] = [3]byte{data[it], data[it+1], data[it+2]}
			it += 3
		}
	case uint64(w) * uint64(h) * 3:
		im.BPP = 24
		if 12+w*h*3 > len(data) {
			return nil, fmt.Errorf("pcx: pixel data truncated")
		}
		im.Pix = append([]byte(nil), data[12:12+w*h*3]...)
	default:
		return nil, ErrNotPCX
	}
	return im, nil
}

// TransparentIndex is the palette index the original engine treats as
// transparent in indexed images (0 = magenta).
const TransparentIndex = 0

// Magenta is the conventional transparent colour of 24bpp H3 PCX images.
var Magenta = [3]byte{255, 0, 255}

// RGBA converts the image to NRGBA. When transparent is true, palette index 0
// (8bpp) or pure magenta (24bpp) becomes fully transparent.
func (im *Image) RGBA(transparent bool) *image.NRGBA {
	out := image.NewNRGBA(image.Rect(0, 0, im.W, im.H))
	for i := 0; i < im.W*im.H; i++ {
		var r, g, b, a byte = 0, 0, 0, 255
		if im.BPP == 8 {
			c := im.Pix[i]
			if transparent && c == TransparentIndex {
				a = 0
			}
			p := im.Palette[c]
			r, g, b = p[0], p[1], p[2]
		} else {
			b0, g0, r0 := im.Pix[i*3], im.Pix[i*3+1], im.Pix[i*3+2]
			if transparent && r0 == Magenta[0] && g0 == Magenta[1] && b0 == Magenta[2] {
				a = 0
			}
			r, g, b = r0, g0, b0
		}
		out.SetNRGBA(i%im.W, i/im.W, color.NRGBA{R: r, G: g, B: b, A: a})
	}
	return out
}
