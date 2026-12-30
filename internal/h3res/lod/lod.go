// Package lod is a clean-room reader for HoMM3 LOD/PAC archives.
//
// Format (measured from original resource bytes; see devdoc/T4-decoders.md):
//
//	0x00  4  "LOD\0" magic (not validated; the count below is)
//	0x08  4  uint32 entry count
//	0x5c  N*32 directory entries, each:
//	       16 bytes  NUL-padded file name
//	        4 bytes  uint32 data offset (absolute)
//	        4 bytes  uint32 full (uncompressed) size
//	        4 bytes  unknown (ignored)
//	        4 bytes  uint32 compressed size (0 = stored raw)
//
// A non-zero compressed size means the bytes at [offset, offset+compressedSize)
// are a zlib stream (RFC 1950, 0x78 header observed) that inflates to fullSize.
package lod

import (
	"bytes"
	"compress/flate"
	"compress/zlib"
	"encoding/binary"
	"fmt"
	"io"
	"os"
	"strings"
)

// Entry is one LOD/PAC directory row.
type Entry struct {
	Name           string
	Offset         uint32
	FullSize       uint32
	CompressedSize uint32
}

// Archive is an opened LOD/PAC archive held in memory.
type Archive struct {
	data    []byte
	entries []Entry
	index   map[string]int // lower-case name -> entries index
}

// Open reads a .lod/.pac file from disk (read-only).
func Open(path string) (*Archive, error) {
	b, err := os.ReadFile(path)
	if err != nil {
		return nil, err
	}
	return Parse(b)
}

// Parse parses an in-memory LOD/PAC archive.
func Parse(data []byte) (*Archive, error) {
	if len(data) < 0x5c {
		return nil, fmt.Errorf("lod: file too short (%d bytes)", len(data))
	}
	n := binary.LittleEndian.Uint32(data[8:12])
	if uint64(0x5c)+uint64(n)*32 > uint64(len(data)) {
		return nil, fmt.Errorf("lod: entry count %d exceeds file (%d bytes)", n, len(data))
	}
	a := &Archive{data: data, entries: make([]Entry, n), index: make(map[string]int, n)}
	for i := uint32(0); i < n; i++ {
		o := 0x5c + int(i)*32
		rawName := data[o : o+16]
		if k := bytes.IndexByte(rawName, 0); k >= 0 {
			rawName = rawName[:k]
		}
		e := Entry{
			Name:           string(rawName),
			Offset:         binary.LittleEndian.Uint32(data[o+16:]),
			FullSize:       binary.LittleEndian.Uint32(data[o+20:]),
			CompressedSize: binary.LittleEndian.Uint32(data[o+28:]),
		}
		a.entries[i] = e
		a.index[strings.ToLower(e.Name)] = int(i)
	}
	return a, nil
}

// Entries returns the directory rows in file order.
func (a *Archive) Entries() []Entry { return a.entries }

// Find looks an entry up by name (case-insensitive, as the original engine does).
func (a *Archive) Find(name string) (Entry, bool) {
	i, ok := a.index[strings.ToLower(name)]
	if !ok {
		return Entry{}, false
	}
	return a.entries[i], true
}

// Names returns all entry names in file order.
func (a *Archive) Names() []string {
	out := make([]string, len(a.entries))
	for i, e := range a.entries {
		out[i] = e.Name
	}
	return out
}

// Read returns the decompressed bytes of the named entry.
func (a *Archive) Read(name string) ([]byte, error) {
	e, ok := a.Find(name)
	if !ok {
		return nil, fmt.Errorf("lod: no entry %q", name)
	}
	return a.ReadEntry(e)
}

// ReadEntry returns the decompressed bytes of one directory entry.
func (a *Archive) ReadEntry(e Entry) ([]byte, error) {
	end := uint64(e.Offset) + uint64(e.FullSize)
	if e.CompressedSize != 0 {
		end = uint64(e.Offset) + uint64(e.CompressedSize)
	}
	if end > uint64(len(a.data)) {
		return nil, fmt.Errorf("lod: entry %q out of range (offset %d, size %d, file %d)", e.Name, e.Offset, end-uint64(e.Offset), len(a.data))
	}
	raw := a.data[e.Offset:end]
	if e.CompressedSize == 0 {
		return raw, nil
	}
	// zlib stream (RFC 1950). Fall back to bare deflate for odd archived entries.
	if out, err := inflate(raw, true); err == nil {
		return out, nil
	}
	return inflate(raw, false)
}

func inflate(raw []byte, withZlibHeader bool) ([]byte, error) {
	var r io.Reader
	var err error
	if withZlibHeader {
		zr, e := zlib.NewReader(bytes.NewReader(raw))
		if e != nil {
			return nil, e
		}
		defer zr.Close()
		r = zr
	} else {
		fr := flate.NewReader(bytes.NewReader(raw))
		defer fr.Close()
		r = fr
	}
	out, err := io.ReadAll(r)
	if err != nil {
		return nil, err
	}
	return out, nil
}
