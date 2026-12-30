// Package def is a clean-room decoder for HoMM3 .DEF sprite animation files.
//
// File layout (measured from original resources and the format description in
// devdoc/dependency-research.md §2 — interfaces only, no GPL code):
//
//	0x00 4 uint32 type (0x42 battle sprite, 0x43 map object, 0x44 map hero,
//	                  0x45 terrain tile, 0x47 interface, 0x49 battle hero)
//	0x04 4 uint32 default frame width
//	0x08 4 uint32 default frame height
//	0x0c 4 uint32 number of animation groups (blocks)
//	0x10 256*3 palette (r,g,b); index 0 is the transparent colour
//	then, per group:
//	  uint32 groupID, uint32 frameCount, 8 unknown bytes,
//	  frameCount * 13 bytes frame name, frameCount * uint32 frame offsets
//
// Each frame starts with eight uint32: size, format, fullW, fullH, w, h,
// leftMargin, topMargin, followed by pixel data in one of four formats:
//
//	0 raw palette indices, h rows of w bytes
//	1 per-row uint32 offsets (relative to pixel base), rows are (type, len)
//	  segments: type 0xFF = raw bytes, else RLE fill; len byte + 1
//	2 one uint16 offset at the pixel base, then (code=seg>>5, len=(seg&31)+1)
//	  RLE segments: code 7 = raw bytes, else fill; rows follow sequentially
//	3 like 2 but with a per-row, per-32-pixel-chunk uint16 offset table
//	  (h * (w/32) entries)
//
// Legacy format-1 files (e.g. SGTWMTA.DEF) declare w>fullW and h>fullH; then
// the margins are 0, w/h fall back to fullW/fullH and the pixel base moves
// 16 bytes earlier.
package def

import (
	"encoding/binary"
	"fmt"
)

// Palette is an embedded 256-colour DEF palette.
type Palette [256][3]byte

// Group is one animation block (group ID = animation role).
type Group struct {
	ID      int
	Names   []string
	Offsets []uint32
}

// File is a parsed DEF animation.
type File struct {
	Type    uint32
	Width   uint32
	Height  uint32
	Palette Palette
	Groups  []Group
	byID    map[int]int
	data    []byte
}

// FrameInfo is the 8-uint32 frame descriptor.
type FrameInfo struct {
	Size   uint32
	Format uint32
	FullW  int
	FullH  int
	W      int
	H      int
	Left   int
	Top    int
}

// Frame is a decoded frame: W*H palette indices plus placement inside the
// fullW x fullH canvas at (Left, Top).
type Frame struct {
	FrameInfo
	Pixels []byte // len W*H, palette indices; index 0 is transparent
}

// Parse parses a DEF file held in memory.
func Parse(data []byte) (*File, error) {
	if len(data) < 16+256*3 {
		return nil, fmt.Errorf("def: file too short (%d bytes)", len(data))
	}
	f := &File{
		Type:   binary.LittleEndian.Uint32(data[0:4]),
		Width:  binary.LittleEndian.Uint32(data[4:8]),
		Height: binary.LittleEndian.Uint32(data[8:12]),
		byID:   map[int]int{},
		data:   data,
	}
	n := int(binary.LittleEndian.Uint32(data[12:16]))
	it := 16
	for i := 0; i < 256; i++ {
		f.Palette[i] = [3]byte{data[it], data[it+1], data[it+2]}
		it += 3
	}
	for b := 0; b < n; b++ {
		if it+16 > len(data) {
			return nil, fmt.Errorf("def: truncated group header %d", b)
		}
		id := int(binary.LittleEndian.Uint32(data[it : it+4]))
		cnt := int(binary.LittleEndian.Uint32(data[it+4 : it+8]))
		it += 16 // id, count, 8 unknown bytes
		if cnt < 0 || it+cnt*13+cnt*4 > len(data) {
			return nil, fmt.Errorf("def: truncated group %d (%d frames)", id, cnt)
		}
		g := Group{ID: id, Names: make([]string, cnt), Offsets: make([]uint32, cnt)}
		for j := 0; j < cnt; j++ {
			nm := data[it : it+13]
			for k, c := range nm {
				if c == 0 {
					nm = nm[:k]
					break
				}
			}
			g.Names[j] = string(nm)
			it += 13
		}
		for j := 0; j < cnt; j++ {
			g.Offsets[j] = binary.LittleEndian.Uint32(data[it : it+4])
			it += 4
		}
		f.byID[id] = len(f.Groups)
		f.Groups = append(f.Groups, g)
	}
	return f, nil
}

// HasGroup reports whether group id is present.
func (f *File) HasGroup(id int) bool {
	_, ok := f.byID[id]
	return ok
}

// GroupFrames returns the frame count of a group (0 when absent).
func (f *File) GroupFrames(id int) int {
	i, ok := f.byID[id]
	if !ok {
		return 0
	}
	return len(f.Groups[i].Offsets)
}

// FrameInfoAt returns the descriptor of frame idx in group id.
func (f *File) FrameInfoAt(id, idx int) (FrameInfo, error) {
	gi, ok := f.byID[id]
	if !ok {
		return FrameInfo{}, fmt.Errorf("def: no group %d", id)
	}
	g := f.Groups[gi]
	if idx < 0 || idx >= len(g.Offsets) {
		return FrameInfo{}, fmt.Errorf("def: group %d has no frame %d", id, idx)
	}
	off := int(g.Offsets[idx])
	if off < 0 || off+32 > len(f.data) {
		return FrameInfo{}, fmt.Errorf("def: frame %d/%d offset %d out of range", id, idx, off)
	}
	u := func(k int) uint32 { return binary.LittleEndian.Uint32(f.data[off+k*4 : off+k*4+4]) }
	return FrameInfo{
		Size:   u(0),
		Format: u(1),
		FullW:  int(u(2)),
		FullH:  int(u(3)),
		W:      int(u(4)),
		H:      int(u(5)),
		Left:   int(u(6)),
		Top:    int(u(7)),
	}, nil
}

// DecodeFrame decodes frame idx of group id into palette indices.
func (f *File) DecodeFrame(id, idx int) (*Frame, error) {
	gi, ok := f.byID[id]
	if !ok {
		return nil, fmt.Errorf("def: no group %d", id)
	}
	off := int(f.Groups[gi].Offsets[idx])
	d := f.data
	info, err := f.FrameInfoAt(id, idx)
	if err != nil {
		return nil, err
	}
	cur := off + 32
	if info.Format == 1 && info.W > info.FullW && info.H > info.FullH {
		info.Left, info.Top = 0, 0
		info.W, info.H = info.FullW, info.FullH
		cur -= 16
	}
	if info.W < 0 || info.H < 0 || info.W > 1<<16 || info.H > 1<<16 {
		return nil, fmt.Errorf("def: frame %d/%d bad dimensions %dx%d", id, idx, info.W, info.H)
	}
	base := cur
	px := make([]byte, info.W*info.H)
	fr := &Frame{FrameInfo: info, Pixels: px}
	w, h := info.W, info.H
	if w == 0 || h == 0 {
		return fr, nil
	}
	switch info.Format {
	case 0:
		if base+w*h > len(d) {
			return nil, fmt.Errorf("def: frame %d/%d raw data truncated", id, idx)
		}
		copy(px, d[base:base+w*h])
	case 1:
		if base+h*4 > len(d) {
			return nil, fmt.Errorf("def: frame %d/%d row table truncated", id, idx)
		}
		for y := 0; y < h; y++ {
			rowOff := int(binary.LittleEndian.Uint32(d[base+y*4:]))
			c := base + rowOff
			x := 0
			for x < w {
				if c+2 > len(d) {
					return nil, fmt.Errorf("def: frame %d/%d fmt1 row %d truncated", id, idx, y)
				}
				segType := int(d[c])
				length := int(d[c+1]) + 1
				c += 2
				n := length
				if x+n > w {
					n = w - x
				}
				if segType == 0xFF {
					if c+n > len(d) {
						return nil, fmt.Errorf("def: frame %d/%d fmt1 raw run truncated", id, idx)
					}
					copy(px[y*w+x:y*w+x+n], d[c:c+n])
					c += length
				} else {
					for k := 0; k < n; k++ {
						px[y*w+x+k] = byte(segType)
					}
				}
				x += length
			}
		}
	case 2, 3:
		var c int
		chunks := 1
		if info.Format == 3 {
			chunks = w / 32
			if chunks < 1 {
				chunks = 1
			}
			if base+h*chunks*2 > len(d) {
				return nil, fmt.Errorf("def: frame %d/%d fmt3 offset table truncated", id, idx)
			}
		} else {
			if base+2 > len(d) {
				return nil, fmt.Errorf("def: frame %d/%d fmt2 offset truncated", id, idx)
			}
			c = base + int(binary.LittleEndian.Uint16(d[base:]))
		}
		for y := 0; y < h; y++ {
			if info.Format == 3 {
				o := base + y*chunks*2
				c = base + int(binary.LittleEndian.Uint16(d[o:]))
			}
			x := 0
			for x < w {
				if c >= len(d) {
					return nil, fmt.Errorf("def: frame %d/%d fmt%d row %d truncated", id, idx, info.Format, y)
				}
				seg := d[c]
				c++
				code := int(seg >> 5)
				length := int(seg&31) + 1
				n := length
				if x+n > w {
					n = w - x
				}
				if code == 7 {
					if c+n > len(d) {
						return nil, fmt.Errorf("def: frame %d/%d fmt%d raw run truncated", id, idx, info.Format)
					}
					copy(px[y*w+x:y*w+x+n], d[c:c+n])
					c += length
				} else {
					for k := 0; k < n; k++ {
						px[y*w+x+k] = byte(code)
					}
				}
				x += length
			}
		}
	default:
		return nil, fmt.Errorf("def: unsupported pixel format %d", info.Format)
	}
	return fr, nil
}
