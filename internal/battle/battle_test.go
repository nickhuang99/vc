package battle

import (
	"testing"

	"vc/internal/scene"
)

func TestDefaultEventsDeterministic(t *testing.T) {
	a := DefaultEvents(7, 424242)
	b := DefaultEvents(7, 424242)
	if len(a) != len(b) || len(a) == 0 {
		t.Fatalf("len %d vs %d", len(a), len(b))
	}
	for i := range a {
		if a[i] != b[i] {
			t.Fatalf("event %d differs: %+v vs %+v", i, a[i], b[i])
		}
	}
	// Must include attack, hit, move, death and valid actor/target indices.
	seen := map[string]bool{}
	for _, e := range a {
		seen[e.Kind] = true
		if e.Actor < 0 || e.Actor >= 7 || e.Target < 0 || e.Target >= 7 {
			t.Fatalf("event out of range: %+v", e)
		}
	}
	for _, k := range []string{"attack", "hit", "move", "death"} {
		if !seen[k] {
			t.Fatalf("missing kind %q", k)
		}
	}
	// Different seed must still produce valid events (rotation).
	for _, e := range DefaultEvents(7, 1) {
		if e.Actor < 0 || e.Actor >= 7 {
			t.Fatalf("seed 1 event out of range: %+v", e)
		}
	}
	if DefaultEvents(0, 1) != nil {
		t.Fatal("0 stacks should give no events")
	}
}

func TestScriptedCoreUsesSceneEvents(t *testing.T) {
	s := &scene.Scene{
		Cols: 4, Rows: 4, Tile: 32, Terrain: make([]int, 16),
		Hero:   scene.Hero{Def: "AH00_.def", X: 0, Y: 0},
		Stacks: []scene.Stack{{Name: "a", Def: "D.def", X: 1, Y: 0}},
		Events: []scene.Event{{Kind: "attack", Actor: 0, Target: 0, Frames: 3}},
	}
	c := NewScriptedCore(s)
	ev := c.Events()
	if len(ev) != 1 || ev[0].Kind != "attack" {
		t.Fatalf("events = %+v", ev)
	}
}
