// Package render is the unified-viewport renderer: one window that shows the
// strategic map (terrain tiles + hero + army stacks on strategic free cells)
// and the battle action (creature sprite animation groups) using the same
// camera. The window size in tiles IS the tactical size — moving the camera
// (smooth, sub-tile offsets) is the only difference between "strategic" and
// "tactical" views.
package render

import (
	"fmt"
	"hash/fnv"
	"image"
	"image/color"
	"math"
	"strings"

	"vc/internal/battle"
	"vc/internal/h3res/def"
	"vc/internal/h3res/lod"
	"vc/internal/scene"
)

// AssetSet holds the read-only original resource archives.
type AssetSet struct {
	Sprite *lod.Archive // H3sprite.lod (terrain tiles, hero, battle sprites)
	Bitmap *lod.Archive // H3bitmap.lod (PCX, PAL)
	defs   map[string]*def.File
}

// NewAssetSet opens the two LOD archives read-only.
func NewAssetSet(spriteLOD, bitmapLOD string) (*AssetSet, error) {
	sp, err := lod.Open(spriteLOD)
	if err != nil {
		return nil, err
	}
	bm, err := lod.Open(bitmapLOD)
	if err != nil {
		return nil, err
	}
	return &AssetSet{Sprite: sp, Bitmap: bm, defs: map[string]*def.File{}}, nil
}

// Def loads (and caches) a DEF entry by name from the sprite LOD.
func (a *AssetSet) Def(name string) (*def.File, error) {
	key := strings.ToLower(name)
	if d, ok := a.defs[key]; ok {
		return d, nil
	}
	raw, err := a.Sprite.Read(name)
	if err != nil {
		return nil, err
	}
	d, err := def.Parse(raw)
	if err != nil {
		return nil, fmt.Errorf("%s: %w", name, err)
	}
	a.defs[key] = d
	return d, nil
}

// Viewport describes the unified camera: a Cols x Rows tile window whose
// top-left corner in strategic-map pixel space is (X, Y) (fractional for
// smooth panning). Tile is the on-screen size of one strategic tile in px.
type Viewport struct {
	Cols, Rows int
	Tile       int
	X, Y       float64 // top-left in strategic pixel coords (tile = Tile px)
}

// Width returns the viewport pixel width.
func (v Viewport) Width() int { return v.Cols * v.Tile }

// Height returns the viewport pixel height.
func (v Viewport) Height() int { return v.Rows * v.Tile }

// Options control one rendered frame.
type Options struct {
	// Beat is the animation beat (one model turn).
	Beat int
	// Active is the stack index currently acting (-1 = none), used to pick its
	// animation group/frame.
	Active int
	// Roles maps stack index -> animation role ("standing","move","attack",
	// "hit","death"), set per beat from the battle-core events.
	Roles map[int]string
	// FrameFor maps stack index -> frame index inside its group.
	FrameFor map[int]int
	// Overlay draws a faithful cell outline for the hero (yellow) and each
	// stack footprint (cyan; big unit = both cells) — thin 1-px border only,
	// nothing painted over the sprites.
	Overlay bool
	// SpriteScale scales battle sprites (1.0 = native 450x400).
	SpriteScale float64
}

// Renderer renders frames from a scene and its assets.
type Renderer struct {
	Assets *AssetSet
	Scene  *scene.Scene
}

// NewRenderer builds a renderer.
func NewRenderer(a *AssetSet, s *scene.Scene) *Renderer { return &Renderer{Assets: a, Scene: s} }

// PixelsToTiles converts a pixel offset to tile units.
func PixelsToTiles(px, tile int) float64 { return float64(px) / float64(tile) }

func hash2(seed, x, y int) uint32 {
	h := fnv.New32a()
	fmt.Fprintf(h, "%d:%d:%d", seed, x, y)
	return h.Sum32()
}

// DrawTile draws the strategic terrain tile at strategic cell (x,y) when it is
// visible in the viewport.
func (r *Renderer) drawTile(dst *image.NRGBA, v Viewport, x, y int) error {
	tc := r.Scene.TileAt(x, y)
	name := scene.TerrainNames[tc]
	if name == "" {
		name = scene.TerrainNames[scene.TerrainDirt]
	}
	d, err := r.Assets.Def(name)
	if err != nil {
		// Fall back to dirt if a terrain DEF is missing.
		d, err = r.Assets.Def(scene.TerrainNames[scene.TerrainDirt])
		if err != nil {
			return err
		}
	}
	if !d.HasGroup(0) {
		return nil
	}
	n := d.GroupFrames(0)
	if n == 0 {
		return nil
	}
	fi := int(hash2(r.Scene.Seed, x, y) % uint32(n))
	fr, err := d.DecodeFrame(0, fi)
	if err != nil {
		return err
	}
	// Tile DEF frames are 32x32 (fullW x fullH). Scale to Tile px.
	sx := int(math.Round(float64(v.X)))
	sy := int(math.Round(float64(v.Y)))
	px := x*v.Tile - sx
	py := y*v.Tile - sy
	drawFrameScaled(dst, fr, d.Palette, px, py, v.Tile, v.Tile, defAlpha)
	return nil
}

// defAlpha is the DEF transparency rule: 0 = transparent, 1 = 75% shadow
// border, 4 = 50% shadow body, everything else opaque.
func defAlpha(idx byte) uint8 {
	switch idx {
	case 0:
		return 0
	case 1:
		return 64
	case 4:
		return 128
	}
	return 255
}

// drawFrameScaled blits a palette-indexed DEF frame at (dx,dy) into dst,
// scaled to (w,h) via nearest-neighbour. Index 0 is transparent (unless
// opaque is true). Placement uses the frame's margins: the full canvas top-left
// is at (dx - Left*scale, dy - Top*scale) scaled by w/fullW.
func drawFrameScaled(dst *image.NRGBA, fr *def.Frame, pal def.Palette, dx, dy, w, h int, alphaOf func(idx byte) uint8) {
	if fr.W == 0 || fr.H == 0 || w <= 0 || h <= 0 {
		return
	}
	fullW := fr.FullW
	fullH := fr.FullH
	if fullW <= 0 || fullH <= 0 {
		fullW, fullH = fr.W, fr.H
	}
	scaleX := float64(w) / float64(fullW)
	scaleY := float64(h) / float64(fullH)
	// Offset of the frame's pixel rect inside the full canvas, scaled.
	ox := float64(fr.Left) * scaleX
	oy := float64(fr.Top) * scaleY
	sw := float64(fr.W) * scaleX
	sh := float64(fr.H) * scaleY
	x0 := int(math.Floor(float64(dx) + ox))
	y0 := int(math.Floor(float64(dy) + oy))
	x1 := int(math.Ceil(float64(dx) + ox + sw))
	y1 := int(math.Ceil(float64(dy) + oy + sh))
	b := dst.Bounds()
	for py := y0; py < y1; py++ {
		if py < b.Min.Y || py >= b.Max.Y {
			continue
		}
		fy := int((float64(py) - (float64(dy) + oy)) / scaleY)
		if fy < 0 || fy >= fr.H {
			continue
		}
		for px := x0; px < x1; px++ {
			if px < b.Min.X || px >= b.Max.X {
				continue
			}
			fx := int((float64(px) - (float64(dx) + ox)) / scaleX)
			if fx < 0 || fx >= fr.W {
				continue
			}
			idx := fr.Pixels[fy*fr.W+fx]
			a := alphaOf(idx)
			if a == 0 {
				continue
			}
			c := pal[idx]
			if a == 255 {
				dst.SetNRGBA(px, py, color.NRGBA{R: c[0], G: c[1], B: c[2], A: 255})
				continue
			}
			// Shadow indices are partial black over the destination.
			d := dst.NRGBAAt(px, py)
			blend := float64(a) / 255.0
			nr := uint8(float64(d.R) * (1 - blend))
			ng := uint8(float64(d.G) * (1 - blend))
			nb := uint8(float64(d.B) * (1 - blend))
			dst.SetNRGBA(px, py, color.NRGBA{R: nr, G: ng, B: nb, A: 255})
		}
	}
}

// roleGroups is the standard creature DEF group-id table (behavioural map of
// animation roles to group IDs, measured from the original creature DEFs and
// the documented creature animation contract): 0 MOVING, 1 MOUSEON, 2 HOLDING,
// 3 HITTED, 4 DEFENCE, 5 DEATH, 11 ATTACK_UP, 12 ATTACK_FRONT, 13 ATTACK_DOWN,
// 14 SHOOT_UP, 15 SHOOT_FRONT, 16 SHOOT_DOWN, 20 MOVE_START, 21 MOVE_END.
// A scene may override a stack's role list; when the list is empty the
// standard default table below is used.
var roleGroups = map[string]int{
	"move":     0,
	"standing": 2,
	"idle":     2,
	"hit":      3,
	"death":    5,
	"attack":   12,
	"shoot":    15,
}

// groupID resolves a stack's animation role to a DEF group id. A stack's
// Groups list, when non-empty, is [standing, move, attack, hit, death] and
// takes precedence; otherwise the standard creature group table applies.
func groupID(d *def.File, st *scene.Stack, kind string) (int, bool) {
	if len(st.Groups) > 0 {
		role := 0
		switch kind {
		case "standing", "idle":
			role = 0
		case "move":
			role = 1
		case "attack", "shoot":
			role = 2
		case "hit":
			role = 3
		case "death":
			role = 4
		}
		if role < len(st.Groups) {
			if id, ok := parseGroup(st.Groups[role], d); ok {
				return id, true
			}
			// Groups may name roles instead of IDs.
			if id, ok := roleGroups[st.Groups[role]]; ok && d.HasGroup(id) {
				return id, true
			}
		}
	}
	if id, ok := roleGroups[kind]; ok && d.HasGroup(id) {
		return id, true
	}
	if d.HasGroup(2) {
		return 2, true
	}
	if d.HasGroup(0) {
		return 0, true
	}
	if len(d.Groups) > 0 {
		return d.Groups[0].ID, true
	}
	return 0, false
}

func parseGroup(s string, d *def.File) (int, bool) {
	if s == "" {
		return 0, false
	}
	// Accept numeric group IDs; named groups are resolved by the caller.
	n := 0
	ok := true
	for _, c := range s {
		if c < '0' || c > '9' {
			ok = false
			break
		}
		n = n*10 + int(c-'0')
	}
	if ok && d.HasGroup(n) {
		return n, true
	}
	return 0, false
}

// drawStackSprite draws a stack's battle sprite frame with its margins so the
// sprite's full canvas bottom-centre sits on the stack's strategic anchor.
func (r *Renderer) drawStackSprite(dst *image.NRGBA, v Viewport, st *scene.Stack, kind string, frameIdx int, scale float64) error {
	d, err := r.Assets.Def(st.Def)
	if err != nil {
		return err
	}
	gid, ok := groupID(d, st, kind)
	if !ok {
		return nil
	}
	n := d.GroupFrames(gid)
	if n == 0 {
		return nil
	}
	if frameIdx < 0 {
		frameIdx = 0
	}
	fr, err := d.DecodeFrame(gid, frameIdx%n)
	if err != nil {
		return err
	}
	// Scale full canvas to tile-proportional size: a 450x400 battle sprite
	// spans ~2.5 tiles wide when scale=1 and Tile=32 -> use SpriteScale.
	fullW := float64(fr.FullW)
	if fullW <= 0 {
		fullW = float64(d.Width)
	}
	w := int(math.Round(fullW * scale))
	h := int(math.Round(float64(fr.FullH) * scale))
	if h <= 0 {
		h = int(math.Round(float64(d.Height) * scale))
	}
	// Anchor: bottom-centre of the full sprite canvas on the stack's cell
	// (big unit: between the two cells).
	tx := st.X*v.Tile + v.Tile/2
	if st.Big {
		tx += v.Tile / 2
	}
	ty := st.Y*v.Tile + v.Tile
	dx := tx - w/2 - int(math.Round(v.X))
	dy := ty - h - int(math.Round(v.Y))
	// DEF transparency (clean-room behavioural rule, measured from the
	// original resources): palette index 0 is the transparent key; index 1 is
	// the 75% shadow border and index 4 the 50% shadow body, drawn as partial
	// black. All other indices are opaque.
	drawFrameScaled(dst, fr, d.Palette, dx, dy, w, h, defAlpha)
	return nil
}

// Render produces one viewport frame as NRGBA.
func (r *Renderer) Render(v Viewport, o Options) (*image.NRGBA, error) {
	if v.Tile <= 0 {
		v.Tile = r.Scene.Tile
	}
	img := image.NewNRGBA(image.Rect(0, 0, v.Width(), v.Height()))
	// Fill background (dark).
	for i := 0; i < len(img.Pix); i += 4 {
		img.Pix[i], img.Pix[i+1], img.Pix[i+2], img.Pix[i+3] = 16, 16, 24, 255
	}
	// Visible strategic tile range.
	x0 := int(math.Floor(v.X / float64(v.Tile)))
	y0 := int(math.Floor(v.Y / float64(v.Tile)))
	x1 := int(math.Ceil((v.X + float64(v.Width())) / float64(v.Tile)))
	y1 := int(math.Ceil((v.Y + float64(v.Height())) / float64(v.Tile)))
	for y := y0; y <= y1; y++ {
		for x := x0; x <= x1; x++ {
			if x < 0 || y < 0 || x >= r.Scene.Cols || y >= r.Scene.Rows {
				continue
			}
			if err := r.drawTile(img, v, x, y); err != nil {
				return nil, err
			}
		}
	}
	scale := o.SpriteScale
	if scale <= 0 {
		scale = 1.0
	}
	// Hero sprite (map hero DEF) anchored on the hero's single cell.
	if hd := r.Scene.Hero.Def; hd != "" {
		if d, err := r.Assets.Def(hd); err == nil && len(d.Groups) > 0 {
			g := d.Groups[0]
			if len(g.Offsets) > 0 {
				if fr, err := d.DecodeFrame(g.ID, 0); err == nil {
					fw, fh := fr.FullW, fr.FullH
					if fw <= 0 || fh <= 0 {
						fw, fh = fr.W, fr.H
					}
					if scale > 0 && scale != 1.0 {
						fw = int(math.Round(float64(fw) * scale))
						fh = int(math.Round(float64(fh) * scale))
					}
					// Hero sprite anchored bottom-centre on its single cell.
					cx := r.Scene.Hero.X*v.Tile + v.Tile/2 - int(math.Round(v.X))
					by := r.Scene.Hero.Y*v.Tile + v.Tile - int(math.Round(v.Y))
					drawFrameScaled(img, fr, d.Palette, cx-fw/2, by-fh, fw, fh, defAlpha)
				}
			}
		}
	}
	// Stacks: draw sprites (back-to-front by y), then overlay.
	order := make([]int, len(r.Scene.Stacks))
	for i := range order {
		order[i] = i
	}
	// Simple insertion sort by y (stable, tiny n).
	for i := 1; i < len(order); i++ {
		for j := i; j > 0 && r.Scene.Stacks[order[j]].Y < r.Scene.Stacks[order[j-1]].Y; j-- {
			order[j], order[j-1] = order[j-1], order[j]
		}
	}
	for _, idx := range order {
		st := &r.Scene.Stacks[idx]
		kind := "standing"
		frame := 0
		if k, ok := o.Roles[idx]; ok && k != "" {
			kind = k
		} else if o.Active == idx {
			kind = "attack"
		}
		if f, ok := o.FrameFor[idx]; ok {
			frame = f
		}
		if err := r.drawStackSprite(img, v, st, kind, frame, scale); err != nil {
			return nil, err
		}
	}
	if o.Overlay {
		drawOverlay(img, v, r.Scene)
	}
	return img, nil
}

// RoleKinds maps battle event kinds to stack animation roles.
func roleForEvent(kind string) string {
	switch kind {
	case "attack":
		return "attack"
	case "hit":
		return "hit"
	case "move":
		return "move"
	case "death":
		return "death"
	default:
		return "standing"
	}
}

func drawOverlay(img *image.NRGBA, v Viewport, s *scene.Scene) {
	ox, oy := int(math.Round(v.X)), int(math.Round(v.Y))
	rect := func(x, y, w, h int, c color.NRGBA) {
		x0, y0 := x-ox, y-oy
		for i := 0; i < w; i++ {
			img.SetNRGBA(x0+i, y0, c)
			img.SetNRGBA(x0+i, y0+h-1, c)
		}
		for j := 0; j < h; j++ {
			img.SetNRGBA(x0, y0+j, c)
			img.SetNRGBA(x0+w-1, y0+j, c)
		}
	}
	// Hero cell: yellow.
	hc := color.NRGBA{255, 230, 0, 255}
	rect(s.Hero.X*v.Tile, s.Hero.Y*v.Tile, v.Tile, v.Tile, hc)
	// Stack footprints: cyan; big = 2 cells.
	sc := color.NRGBA{0, 230, 255, 255}
	for i := range s.Stacks {
		st := &s.Stacks[i]
		for _, c := range st.Footprint() {
			rect(c[0]*v.Tile, c[1]*v.Tile, v.Tile, v.Tile, sc)
		}
	}
}

// PanPath describes a smooth camera move from (X0,Y0) to (X1,Y1) over n
// frames in tile units (ease-in-out). The viewport size stays constant — the
// window size IS the tactical size.
type PanPath struct {
	X0, Y0, X1, Y1 float64 // tile units
}

// At returns the camera position (tile units) at frame i of n (smoothstep).
func (p PanPath) At(i, n int) (float64, float64) {
	if n <= 1 {
		return p.X0, p.Y0
	}
	t := float64(i) / float64(n-1)
	// Smoothstep easing.
	s := t * t * (3 - 2*t)
	return p.X0 + (p.X1-p.X0)*s, p.Y0 + (p.Y1-p.Y0)*s
}

// PanTo builds a pan path from current pixel origin to a target tile origin.
func PanTo(tile int, x0px, y0px float64, tx, ty float64) PanPath {
	return PanPath{X0: x0px / float64(tile), Y0: y0px / float64(tile), X1: tx, Y1: ty}
}

// SceneFromCore is a helper: the battle adapter's event list can be attached to
// a scene so the renderer can pick the acting stack kind per beat.
func SceneFromCore(s *scene.Scene, c battle.Core) (*scene.Scene, error) { return s, nil }
