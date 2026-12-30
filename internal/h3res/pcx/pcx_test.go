package pcx

import (
	"encoding/binary"
	"testing"
)

func makePCX8(w, h int, pix []byte, pal [256][3]byte) []byte {
	out := make([]byte, 12+len(pix)+256*3)
	binary.LittleEndian.PutUint32(out[0:], uint32(w*h))
	binary.LittleEndian.PutUint32(out[4:], uint32(w))
	binary.LittleEndian.PutUint32(out[8:], uint32(h))
	copy(out[12:], pix)
	it := 12 + len(pix)
	for i := 0; i < 256; i++ {
		out[it] = pal[i][0]
		out[it+1] = pal[i][1]
		out[it+2] = pal[i][2]
		it += 3
	}
	return out
}

func makePCX24(w, h int, bgr []byte) []byte {
	out := make([]byte, 12+len(bgr))
	binary.LittleEndian.PutUint32(out[0:], uint32(w*h*3))
	binary.LittleEndian.PutUint32(out[4:], uint32(w))
	binary.LittleEndian.PutUint32(out[8:], uint32(h))
	copy(out[12:], bgr)
	return out
}

func TestPCX8(t *testing.T) {
	var pal [256][3]byte
	pal[0] = [3]byte{255, 0, 255} // transparent magenta
	pal[1] = [3]byte{10, 20, 30}
	pal[2] = [3]byte{40, 50, 60}
	raw := makePCX8(2, 2, []byte{0, 1, 2, 1}, pal)
	if !IsPCX(raw) {
		t.Fatal("IsPCX = false for valid 8bpp")
	}
	im, err := Parse(raw)
	if err != nil {
		t.Fatal(err)
	}
	if im.BPP != 8 || im.W != 2 || im.H != 2 {
		t.Fatalf("got bpp=%d %dx%d", im.BPP, im.W, im.H)
	}
	rgba := im.RGBA(true)
	if a := rgba.NRGBAAt(0, 0).A; a != 0 {
		t.Fatalf("index 0 alpha = %d, want 0 (transparent)", a)
	}
	p := rgba.NRGBAAt(1, 0)
	if p.R != 10 || p.G != 20 || p.B != 30 || p.A != 255 {
		t.Fatalf("pixel(1,0) = %+v", p)
	}
	// opaque mode keeps index 0 opaque
	rgba2 := im.RGBA(false)
	if a := rgba2.NRGBAAt(0, 0).A; a != 255 {
		t.Fatalf("opaque mode alpha = %d", a)
	}
}

func TestPCX24(t *testing.T) {
	// BGR order; pixel 0 pure magenta -> transparent; pixel 1 = r=1,g=2,b=3
	raw := makePCX24(2, 1, []byte{255, 0, 255, 3, 2, 1})
	if !IsPCX(raw) {
		t.Fatal("IsPCX = false for valid 24bpp")
	}
	im, err := Parse(raw)
	if err != nil {
		t.Fatal(err)
	}
	if im.BPP != 24 {
		t.Fatalf("bpp = %d", im.BPP)
	}
	rgba := im.RGBA(true)
	if a := rgba.NRGBAAt(0, 0).A; a != 0 {
		t.Fatalf("magenta alpha = %d, want 0", a)
	}
	p := rgba.NRGBAAt(1, 0)
	if p.R != 1 || p.G != 2 || p.B != 3 || p.A != 255 {
		t.Fatalf("pixel(1,0) = %+v", p)
	}
}

func TestParseRejectsBadHeader(t *testing.T) {
	bad := []byte{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12}
	if IsPCX(bad) {
		t.Fatal("IsPCX = true for garbage")
	}
	if _, err := Parse(bad); err == nil {
		t.Fatal("Parse(garbage) should fail")
	}
}
