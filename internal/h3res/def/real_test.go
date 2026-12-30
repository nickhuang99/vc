package def

import (
	"os"
	"strings"
	"testing"

	"vc/internal/h3res/lod"
)

// TestRealLODFormats checks real original frames when VC_SPRITE_LOD points at
// H3sprite.lod: every DEF entry parses and the four pixel formats appear and
// decode without error. Skipped when the env var is unset.
func TestRealLODFormats(t *testing.T) {
	p := os.Getenv("VC_SPRITE_LOD")
	if p == "" {
		t.Skip("set VC_SPRITE_LOD to an H3sprite.lod to run")
	}
	a, err := lod.Open(p)
	if err != nil {
		t.Fatal(err)
	}
	seen := map[uint32]int{}
	defs := 0
	for _, e := range a.Entries() {
		l := strings.ToLower(e.Name)
		if !strings.HasSuffix(l, ".def") {
			continue
		}
		raw, err := a.ReadEntry(e)
		if err != nil {
			t.Fatalf("%s: %v", e.Name, err)
		}
		d, err := Parse(raw)
		if err != nil {
			t.Fatalf("%s parse: %v", e.Name, err)
		}
		defs++
		for _, g := range d.Groups {
			if len(g.Offsets) == 0 {
				continue
			}
			fi, err := d.FrameInfoAt(g.ID, 0)
			if err != nil {
				t.Fatalf("%s g%d: %v", e.Name, g.ID, err)
			}
			seen[fi.Format]++
			if _, err := d.DecodeFrame(g.ID, 0); err != nil {
				t.Fatalf("%s g%d f0 fmt%d: %v", e.Name, g.ID, fi.Format, err)
			}
		}
	}
	if defs == 0 {
		t.Fatal("no DEF entries found")
	}
	for _, f := range []uint32{0, 1, 2, 3} {
		if seen[f] == 0 {
			t.Fatalf("format %d never seen in real LOD (saw %v)", f, seen)
		}
	}
	t.Logf("defs=%d first-frame formats=%v", defs, seen)
}
