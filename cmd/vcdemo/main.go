// vcdemo is the reproducible demo entry point for VC T4 (unified viewport).
//
// Usage:
//
//	vcdemo decode --lod DIR [--check]
//	vcdemo demo   --lod DIR --scene FILE --out DIR [--frames N] [--pan]
//	vcdemo hashes --dir DIR
//
// The --lod directory must contain H3sprite.lod and H3bitmap.lod (original
// game files, opened read-only; nothing is ever written there).
package main

import (
	"crypto/sha256"
	"encoding/hex"
	"encoding/json"
	"flag"
	"fmt"
	"image"
	"image/color/palette"
	"image/draw"
	"image/gif"
	"image/png"
	"os"
	"path/filepath"
	"sort"
	"strings"

	"vc/internal/battle"
	"vc/internal/h3res/pcx"
	"vc/internal/render"
	"vc/internal/scene"
)

func main() {
	if len(os.Args) < 2 {
		usage()
		os.Exit(2)
	}
	cmd := os.Args[1]
	args := os.Args[2:]
	var err error
	switch cmd {
	case "decode":
		err = cmdDecode(args)
	case "demo":
		err = cmdDemo(args)
	case "hashes":
		err = cmdHashes(args)
	case "-h", "--help", "help":
		usage()
		return
	default:
		usage()
		os.Exit(2)
	}
	if err != nil {
		fmt.Fprintln(os.Stderr, "vcdemo:", err)
		os.Exit(1)
	}
}

func usage() {
	fmt.Fprintln(os.Stderr, `vcdemo — VC T4 clean-room H3 resource decoder + unified viewport demo
  vcdemo decode --lod DIR [--check]                       decode LOD/DEF/PCX/PAL inventory
  vcdemo demo   --lod DIR --scene FILE --out DIR [flags]  render PNG frames + sha256
  vcdemo hashes --dir DIR                                 print sha256 of PNGs in DIR`)
}

func cmdDecode(args []string) error {
	fs := flag.NewFlagSet("decode", flag.ContinueOnError)
	lodDir := fs.String("lod", "", "directory holding H3sprite.lod / H3bitmap.lod")
	check := fs.Bool("check", false, "decode every DEF frame (format 0/1/2/3) and every PCX header")
	if err := fs.Parse(args); err != nil {
		return err
	}
	if *lodDir == "" {
		return fmt.Errorf("--lod is required")
	}
	rt, err := render.NewAssetSet(filepath.Join(*lodDir, "H3sprite.lod"), filepath.Join(*lodDir, "H3bitmap.lod"))
	if err != nil {
		return err
	}
	sp := rt.Sprite
	bm := rt.Bitmap
	fmt.Printf("H3sprite.lod: %d entries\n", len(sp.Entries()))
	fmt.Printf("H3bitmap.lod: %d entries\n", len(bm.Entries()))
	var defs, msk, sprPCX int
	for _, e := range sp.Entries() {
		l := strings.ToLower(e.Name)
		switch {
		case strings.HasSuffix(l, ".def"):
			defs++
		case strings.HasSuffix(l, ".msk"):
			msk++
		}
	}
	for _, e := range bm.Entries() {
		if strings.HasSuffix(strings.ToLower(e.Name), ".pcx") {
			sprPCX++
		}
	}
	fmt.Printf("sprite LOD: DEF=%d MSK=%d; bitmap LOD: PCX=%d\n", defs, msk, sprPCX)
	if !*check {
		return nil
	}
	// Decode-check every DEF entry: frame formats 0/1/2/3 all must decode.
	fmtCount := map[uint32]int{}
	totalFrames := 0
	bad := 0
	for _, e := range sp.Entries() {
		if !strings.HasSuffix(strings.ToLower(e.Name), ".def") {
			continue
		}
		d, err := rt.Def(e.Name)
		if err != nil {
			fmt.Printf("DEF FAIL %s: %v\n", e.Name, err)
			bad++
			continue
		}
		for _, g := range d.Groups {
			for i := range g.Offsets {
				fi, err := d.FrameInfoAt(g.ID, i)
				if err != nil {
					fmt.Printf("DEF INFO FAIL %s g%d f%d: %v\n", e.Name, g.ID, i, err)
					bad++
					continue
				}
				fmtCount[fi.Format]++
				if _, err := d.DecodeFrame(g.ID, i); err != nil {
					fmt.Printf("DEF DECODE FAIL %s g%d f%d fmt%d: %v\n", e.Name, g.ID, i, fi.Format, err)
					bad++
					continue
				}
				totalFrames++
			}
		}
	}
	fmt.Printf("DEF frames decoded: %d  formats: %v  failures: %d\n", totalFrames, fmtCount, bad)
	// PCX: decode every entry, count 8/24 bpp.
	p8, p24, pbad := 0, 0, 0
	for _, e := range bm.Entries() {
		if !strings.HasSuffix(strings.ToLower(e.Name), ".pcx") {
			continue
		}
		raw, err := bm.ReadEntry(e)
		if err != nil {
			pbad++
			continue
		}
		im, err := pcx.Parse(raw)
		if err != nil {
			fmt.Printf("PCX FAIL %s: %v\n", e.Name, err)
			pbad++
			continue
		}
		if im.BPP == 8 {
			p8++
		} else {
			p24++
		}
	}
	fmt.Printf("PCX decoded: 8bpp=%d 24bpp=%d failures=%d\n", p8, p24, pbad)
	if bad > 0 || pbad > 0 {
		return fmt.Errorf("decode check found %d DEF and %d PCX failures", bad, pbad)
	}
	return nil
}

func cmdDemo(args []string) error {
	fs := flag.NewFlagSet("demo", flag.ContinueOnError)
	lodDir := fs.String("lod", "", "directory holding H3sprite.lod / H3bitmap.lod")
	scenePath := fs.String("scene", "", "scene JSON file")
	outDir := fs.String("out", "", "output directory for PNG frames + manifest")
	frames := fs.Int("frames", 45, "number of animation frames to render")
	pan := fs.Bool("pan", true, "apply the smooth camera pan")
	overlay := fs.Bool("overlay", true, "draw strategic cell outlines for hero/stacks")
	scale := fs.Float64("scale", 1.0, "multiplier on the cell-fit sprite scale (1.0 = fit each sprite to its cell footprint)")
	gifOut := fs.String("gif", "", "also write an animated GIF of the frames to this path")
	decimate := fs.Int("gif-every", 1, "keep every Nth beat in the GIF (PNG frames are always all kept)")
	if err := fs.Parse(args); err != nil {
		return err
	}
	if *lodDir == "" || *scenePath == "" || *outDir == "" {
		return fmt.Errorf("--lod, --scene and --out are required")
	}
	rt, err := render.NewAssetSet(filepath.Join(*lodDir, "H3sprite.lod"), filepath.Join(*lodDir, "H3bitmap.lod"))
	if err != nil {
		return err
	}
	sc, err := scene.Load(*scenePath)
	if err != nil {
		return err
	}
	if err := os.MkdirAll(*outDir, 0o755); err != nil {
		return err
	}
	r := render.NewRenderer(rt, sc)
	core := battle.NewScriptedCore(sc)
	events := core.Events()
	if len(events) == 0 {
		events = battle.DefaultEvents(len(sc.Stacks), sc.Seed)
	}
	// Beat script: each event occupies Frames beats; between events the stack
	// returns to its standing frame. Total beats = sum(Frames).
	type beat struct {
		kind  string
		actor int
		frame int
	}
	var script []beat
	standing := beat{kind: "standing", actor: -1, frame: 0}
	for _, ev := range events {
		nf := ev.Frames
		if nf <= 0 {
			nf = 1
		}
		for f := 0; f < nf; f++ {
			script = append(script, beat{kind: ev.Kind, actor: ev.Actor, frame: f})
		}
		// One standing beat between events.
		script = append(script, standing)
	}
	if len(script) == 0 {
		script = []beat{standing}
	}
	// Camera pan: from (0,0) to the hero-centred tactical window, smooth.
	vp := render.Viewport{Cols: sc.ViewCols, Rows: sc.ViewRows, Tile: sc.Tile}
	// Camera pan path: when --pan is on, the camera moves smoothly from the
	// hero-centred window A (tactical action) to window B (the strategic map
	// corner), keeping the SAME viewport size — the window size IS the
	// tactical size, and sliding is the only thing that differs between the
	// strategic and tactical views.

	// Window A: centred on the hero (clamped inside the region).
	centerWindow := func(targetX, targetY int) (float64, float64) {
		hx := float64(targetX) - float64(vp.Cols)/2
		hy := float64(targetY) - float64(vp.Rows)/2
		if hx < 0 {
			hx = 0
		}
		if hy < 0 {
			hy = 0
		}
		if hx+float64(vp.Cols) > float64(sc.Cols) {
			hx = float64(sc.Cols - vp.Cols)
		}
		if hy+float64(vp.Rows) > float64(sc.Rows) {
			hy = float64(sc.Rows - vp.Rows)
		}
		return hx, hy
	}
	ax, ay := centerWindow(sc.Hero.X, sc.Hero.Y)
	bx, by := 0.0, 0.0
	path := render.PanPath{X0: ax, Y0: ay, X1: bx, Y1: by}
	if pan == nil || !*pan {
		path = render.PanPath{X0: ax, Y0: ay, X1: ax, Y1: ay}
	}
	beats := *frames
	if beats > len(script) {
		beats = len(script)
	}
	type frameRec struct {
		File       string             `json:"file"`
		Beat       int                `json:"beat"`
		Kind       string             `json:"kind"`
		Actor      int                `json:"actor"`
		Frame      int                `json:"frame"`
		ViewX      string             `json:"view_x_tiles"`
		ViewY      string             `json:"view_y_tiles"`
		SHA256     string             `json:"sha256"`
		Placements int                `json:"placements"`
		CentreIn   int                `json:"centre_in"`
		Sprites    []render.Placement `json:"sprites,omitempty"`
	}
	var recs []frameRec
	frameFail := 0
	totalPlace := 0
	totalCentreIn := 0
	var anim *gif.GIF
	if *gifOut != "" {
		anim = &gif.GIF{}
	}
	for i := 0; i < beats; i++ {
		tx, ty := path.At(i, beats-1)
		vp.X = tx * float64(vp.Tile)
		vp.Y = ty * float64(vp.Tile)
		b := script[i]
		var places []render.Placement
		opts := render.Options{
			Beat:        i,
			Active:      b.actor,
			Roles:       map[int]string{},
			FrameFor:    map[int]int{},
			Overlay:     *overlay,
			SpriteScale: *scale,
			Placements:  &places,
		}
		if b.actor >= 0 && b.actor < len(sc.Stacks) {
			opts.Roles[b.actor] = b.kind
			opts.FrameFor[b.actor] = b.frame
		}
		img, err := r.Render(vp, opts)
		if err != nil {
			return fmt.Errorf("beat %d: %w", i, err)
		}
		if anim != nil && *decimate > 0 && i%*decimate == 0 {
			pal := image.NewPaletted(img.Bounds(), palette.Plan9)
			draw.FloydSteinberg.Draw(pal, img.Bounds(), img, image.Point{})
			anim.Image = append(anim.Image, pal)
			anim.Delay = append(anim.Delay, 8**decimate) // 80 ms per beat
		}
		name := fmt.Sprintf("frame-%04d.png", i)
		full := filepath.Join(*outDir, name)
		sum, err := writePNG(full, img)
		if err != nil {
			return err
		}
		// Per-frame cell-fit assertion: every sprite's effective-pixel centre
		// must fall inside its own footprint, and the hero must be >= 80% of
		// the cell height (>= 26 px when the cell is <= 32 px).
		// Sprites whose footprint rect is not FULLY inside the viewport are
		// clipped by the camera window (the pan ends at tile 0,0, which cuts
		// the last row) — reported but not asserted: the assertion is about
		// cell-fit anchoring, not about viewport cropping.
		off := 0
		nIn := 0
		want := 0
		for _, pl := range places {
			if pl.Cell[0] < 0 || pl.Cell[1] < 0 || pl.Cell[2] > vp.Width() || pl.Cell[3] > vp.Height() {
				off++
				continue
			}
			want++
			if pl.CentreIn {
				nIn++
			}
		}
		bad := 0
		for _, pl := range places {
			if pl.Cell[0] < 0 || pl.Cell[1] < 0 || pl.Cell[2] > vp.Width() || pl.Cell[3] > vp.Height() {
				continue
			}
			if !pl.CentreIn {
				bad++
			}
			if pl.Hero {
				minH := (vp.Tile*4 + 4) / 5
				if vp.Tile <= 32 && minH < 26 {
					minH = 26
				}
				if pl.Eff[3]-pl.Eff[1] < minH {
					bad++
				}
			}
		}
		if len(places)-off != want || nIn != want || bad != 0 {
			frameFail++
			fmt.Fprintf(os.Stderr, "vcdemo: placement assertion failed at frame %d: placements=%d visible=%d want=%d centre_in=%d bad=%d\n",
				i, len(places), len(places)-off, want, nIn, bad)
		}
		totalPlace += want
		totalCentreIn += nIn
		recs = append(recs, frameRec{
			File: name, Beat: i, Kind: b.kind, Actor: b.actor, Frame: b.frame,
			ViewX: fmt.Sprintf("%.4f", tx), ViewY: fmt.Sprintf("%.4f", ty), SHA256: sum,
			Placements: len(places), CentreIn: nIn, Sprites: places,
		})
	}
	// Manifest with per-frame hashes + the overall deterministic digest.
	man := map[string]any{
		"scene":        sc.Name,
		"seed":         sc.Seed,
		"viewport_wh":  fmt.Sprintf("%dx%d", vp.Width(), vp.Height()),
		"viewport_til": fmt.Sprintf("%dx%d", vp.Cols, vp.Rows),
		"tile_px":      vp.Tile,
		"cells":        sc.Cells(),
		"stacks":       len(sc.Stacks),
		"sprite_scale": *scale,
		"frames":       recs,
		"placement_assert": map[string]any{
			"frames":             len(recs),
			"placements":         totalPlace,
			"centre_in":          totalCentreIn,
			"frame_failures":     frameFail,
			"expected_per_frame": 1 + len(sc.Stacks),
		},
	}
	b, _ := json.MarshalIndent(man, "", "  ")
	if err := os.WriteFile(filepath.Join(*outDir, "manifest.json"), b, 0o644); err != nil {
		return err
	}
	overall := sha256.New()
	for _, r := range recs {
		overall.Write([]byte(r.SHA256 + "  " + r.File + "\n"))
	}
	if anim != nil {
		f, err := os.Create(*gifOut)
		if err != nil {
			return err
		}
		anim.LoopCount = 0
		err = gif.EncodeAll(f, anim)
		f.Close()
		if err != nil {
			return err
		}
		fmt.Printf("animated gif -> %s (%d frames)\n", *gifOut, len(anim.Image))
	}
	fmt.Printf("rendered %d frames -> %s\n", len(recs), *outDir)
	fmt.Printf("manifest sha256: %s\n", hex.EncodeToString(overall.Sum(nil)))
	fmt.Printf("viewport: %dx%d px (%dx%d tiles of %d px), strategic cells=%d (hero 1 + stacks %d)\n",
		vp.Width(), vp.Height(), vp.Cols, vp.Rows, vp.Tile, sc.Cells(), len(sc.Stacks))
	fmt.Printf("placement assert: %d/%d centre_in (visible sprites), frames=%d, frame_failures=%d\n",
		totalCentreIn, totalPlace, len(recs), frameFail)
	if frameFail > 0 {
		return fmt.Errorf("placement assertion failed in %d frame(s)", frameFail)
	}
	return nil
}

func cmdHashes(args []string) error {
	fs := flag.NewFlagSet("hashes", flag.ContinueOnError)
	dir := fs.String("dir", "", "directory with PNG frames")
	if err := fs.Parse(args); err != nil {
		return err
	}
	if *dir == "" {
		return fmt.Errorf("--dir is required")
	}
	ents, err := os.ReadDir(*dir)
	if err != nil {
		return err
	}
	var names []string
	for _, e := range ents {
		if strings.HasSuffix(e.Name(), ".png") {
			names = append(names, e.Name())
		}
	}
	sort.Strings(names)
	overall := sha256.New()
	for _, n := range names {
		b, err := os.ReadFile(filepath.Join(*dir, n))
		if err != nil {
			return err
		}
		s := sha256.Sum256(b)
		h := hex.EncodeToString(s[:])
		fmt.Printf("%s  %s\n", h, n)
		overall.Write([]byte(h + "  " + n + "\n"))
	}
	fmt.Printf("%s  ALL\n", hex.EncodeToString(overall.Sum(nil)))
	return nil
}

func writePNG(path string, img image.Image) (string, error) {
	f, err := os.Create(path)
	if err != nil {
		return "", err
	}
	if err := png.Encode(f, img); err != nil {
		f.Close()
		return "", err
	}
	if err := f.Close(); err != nil {
		return "", err
	}
	b, err := os.ReadFile(path)
	if err != nil {
		return "", err
	}
	sum := sha256.Sum256(b)
	return hex.EncodeToString(sum[:]), nil
}
