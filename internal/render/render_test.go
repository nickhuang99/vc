package render

import (
	"image"
	"image/color"
	"testing"

	"vc/internal/h3res/def"
	"vc/internal/scene"
)

// TestPanPathSmooth verifies the camera slides smoothly from A to B across
// steps with a constant viewport (window size = tactical size).
func TestPanPathSmooth(t *testing.T) {
	p := PanPath{X0: 5, Y0: 4, X1: 0, Y1: 0}
	n := 11
	prevX, prevY := p.At(0, n)
	if prevX != 5 || prevY != 4 {
		t.Fatalf("start = %v,%v", prevX, prevY)
	}
	for i := 1; i < n; i++ {
		x, y := p.At(i, n)
		if x > prevX || y > prevY {
			t.Fatalf("non-monotonic pan at %d: %v,%v after %v,%v", i, x, y, prevX, prevY)
		}
		// Smoothness: per-step move never exceeds the total span.
		if prevX-x > 5.0 || prevY-y > 4.0 {
			t.Fatalf("jump at %d", i)
		}
		prevX, prevY = x, y
	}
}
func TestPanPathEndpoints(t *testing.T) {
	p := PanPath{X0: 3, Y0: 1, X1: 7, Y1: 9}
	x, y := p.At(9, 10) // i=n-1 is the end
	if x != 7 || y != 9 {
		t.Fatalf("end = %v,%v", x, y)
	}
	// n<=1 returns the start.
	x, y = p.At(0, 1)
	if x != 3 || y != 1 {
		t.Fatalf("n=1 = %v,%v", x, y)
	}
}

func TestPanTo(t *testing.T) {
	p := PanTo(32, 160, 128, 1.5, 2.5)
	if p.X0 != 5 || p.Y0 != 4 || p.X1 != 1.5 || p.Y1 != 2.5 {
		t.Fatalf("PanTo = %+v", p)
	}
}

// TestDrawFrameScaledTransparency verifies the DEF transparency rule:
// index 0 transparent, 1 partial shadow, 4 partial shadow, others opaque.
func TestDrawFrameScaledTransparency(t *testing.T) {
	dst := image.NewNRGBA(image.Rect(0, 0, 4, 1))
	for i := 0; i < 4; i++ {
		dst.SetNRGBA(i, 0, color.NRGBA{R: 200, G: 200, B: 200, A: 255})
	}
	fr := &def.Frame{
		FrameInfo: def.FrameInfo{FullW: 4, FullH: 1, W: 4, H: 1},
		Pixels:    []byte{0, 1, 4, 9},
	}
	var pal def.Palette
	pal[9] = [3]byte{10, 20, 30}
	drawFrameScaled(dst, fr, pal, 0, 0, 4, 1, defAlpha)
	// pixel 0 transparent -> unchanged 200
	if d := dst.NRGBAAt(0, 0); d.R != 200 {
		t.Fatalf("index 0 modified dest: %+v", d)
	}
	// index 1 shadow 75% (alpha 64/255): dest*(1-64/255) ~= 149
	if d := dst.NRGBAAt(1, 0); d.R < 148 || d.R > 150 {
		t.Fatalf("index 1 = %+v, want ~149", d)
	}
	// index 4 shadow 50% (alpha 128/255): dest*(1-128/255) ~= 99.6 -> 99
	if d := dst.NRGBAAt(2, 0); d.R < 98 || d.R > 101 {
		t.Fatalf("index 4 = %+v, want ~100", d)
	}
	// index 9 opaque palette colour
	if d := dst.NRGBAAt(3, 0); d.R != 10 || d.G != 20 || d.B != 30 {
		t.Fatalf("index 9 = %+v", d)
	}
}

func TestDefAlphaValues(t *testing.T) {
	if defAlpha(0) != 0 || defAlpha(1) == 0 || defAlpha(1) == 255 || defAlpha(4) == 0 || defAlpha(4) == 255 || defAlpha(200) != 255 {
		t.Fatal("defAlpha table wrong")
	}
}

func TestTileAtAndBlockedAt(t *testing.T) {
	s := &scene.Scene{Cols: 2, Rows: 2, Terrain: []int{scene.TerrainGrass, scene.TerrainWater, scene.TerrainDirt, scene.TerrainDirt},
		Blocked: []int{0, 0, 1, 0}}
	if s.TileAt(0, 0) != scene.TerrainGrass {
		t.Fatal("tile 0,0")
	}
	if s.TileAt(5, 5) != scene.TerrainDirt {
		t.Fatal("out-of-range should default dirt")
	}
	if !s.BlockedAt(1, 0) || !s.BlockedAt(0, 1) || s.BlockedAt(1, 1) || !s.BlockedAt(-1, 0) {
		t.Fatal("BlockedAt wrong")
	}
}

// TestOpaqueBoxAndFits pins the cell-fit maths that fixed the 640x384
// "creatures dwarf the hero" regression: a battle sprite is scaled UNIFORMLY
// so its effective pixel box fits its strategic footprint (small: 1 cell,
// big: 1.5 cells, width <= footprint span), the hero is >= 80% of the cell
// height, and aspect is never distorted.
func TestOpaqueBoxAndFits(t *testing.T) {
	fr := &def.Frame{
		FrameInfo: def.FrameInfo{FullW: 450, FullH: 400, W: 4, H: 4},
		Pixels: []byte{
			0, 0, 0, 0,
			0, 9, 9, 0,
			0, 9, 9, 0,
			0, 0, 0, 0,
		},
	}
	eb, ok := opaqueBox(fr)
	if !ok || eb.x0 != 1 || eb.y0 != 1 || eb.x1 != 3 || eb.y1 != 3 || eb.w() != 2 || eb.h() != 2 {
		t.Fatalf("opaqueBox = %+v ok=%v", eb, ok)
	}

	// Small unit, wide sprite (88x73): the width binds (<= 1 cell = 32 px),
	// so the uniform fit gives effW <= 32 and effH = 32*73/88 = 26.
	num, den := unitFit(32, false, 88, 73)
	if w := num * 88 / den; w > 32 || w < 30 {
		t.Fatalf("small fit effW = %d, want ~32 (scale %d/%d)", w, num, den)
	}
	if got := num * 73 / den; got != 26 {
		t.Fatalf("small fit effH = %d, want 26 (scale %d/%d)", got, num, den)
	}
	// Small unit, tall sprite (40x78): the height binds (<= 1 cell = 32 px).
	num, den = unitFit(32, false, 40, 78)
	if got := num * 78 / den; got != 32 {
		t.Fatalf("tall small fit effH = %d, want 32 (scale %d/%d)", got, num, den)
	}
	if w := num * 40 / den; w > 32 {
		t.Fatalf("tall small fit effW = %d > 32", w)
	}
	// Big unit: effective height 1.5 cells = 48, width <= 64.
	num, den = unitFit(32, true, 98, 103)
	if got := num * 103 / den; got != 48 {
		t.Fatalf("big fit effH = %d, want 48 (scale %d/%d)", got, num, den)
	}
	if w := num * 98 / den; w > 64 {
		t.Fatalf("big fit effW = %d > 64", w)
	}
	// Hero: >= 26 px at cell 32, width <= 48 (1.5 cells), uniform.
	num, den = heroFit(32, 23, 58)
	if num != 26 || den != 58 {
		t.Fatalf("hero fit = %d/%d, want 26/58", num, den)
	}
	// A tall narrow sprite must not be stretched horizontally.
	num, den = heroFit(32, 10, 100)
	if num*10/den > 48 {
		t.Fatalf("hero fit width exceeds 1.5 cells: %d/%d", num, den)
	}
}

// TestBlitScaledFrameCentred proves the frame's effective pixel centre lands
// on the 2x target centre and the drawn box is box-scaled uniformly.
func TestBlitScaledFrameCentred(t *testing.T) {
	dst := image.NewNRGBA(image.Rect(0, 0, 64, 64))
	fr := &def.Frame{
		FrameInfo: def.FrameInfo{FullW: 10, FullH: 10, W: 10, H: 10, Left: 0, Top: 0},
	}
	fr.Pixels = make([]byte, 100)
	for y := 3; y < 8; y++ {
		for x := 4; x < 7; x++ {
			fr.Pixels[y*10+x] = 9
		}
	}
	eb, _ := opaqueBox(fr)
	var pal def.Palette
	pal[9] = [3]byte{255, 0, 0}
	got, ok := blitFrameCentred(dst, fr, eb, pal, 2*32, 2*32, 4, 3) // scale 4/3, centre (32,32)
	if !ok {
		t.Fatal("no pixels drawn")
	}
	if cx2 := got.x0 + got.x1; cx2 < 62 || cx2 > 65 {
		t.Fatalf("eff centre x2 = %d, want ~64", cx2)
	}
	if cy2 := got.y0 + got.y1; cy2 < 62 || cy2 > 65 {
		t.Fatalf("eff centre y2 = %d, want ~64", cy2)
	}
	// Uniform: the drawn 3x5 box at 4/3 is ~4x6-7; width never exceeds the
	// scaled height ratio by more than rounding.
	w, h := got.w(), got.h()
	if w < 3 || h < 5 || w > 6 || h > 8 {
		t.Fatalf("drawn eff box %dx%d", w, h)
	}
}
