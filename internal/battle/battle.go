// Package battle defines the contract between the viewport renderer and the
// Quick Battle core (T3). T3 is not landed yet; this demo drives the animation
// from a fixed scene (same seed 424242, deterministic script derived from the
// scene when no events are supplied). A concrete T3 implementation plugs in by
// producing the snapshot + event stream described here.
package battle

import (
	"vc/internal/scene"
)

// Snapshot is the battlefield state at one point in time.
type Snapshot struct {
	Seed  int
	Round int
	// Each side's stacks in order; HP/Count reflect the current state.
	Stacks []StackState
	// Current viewport top-left in strategic tile units (for smooth panning).
	ViewX, ViewY int
}

// StackState is one stack's live state on the unified viewport.
type StackState struct {
	Side  int // 0 = hero's side, 1 = enemy
	Name  string
	X, Y  int // strategic cell (big unit also occupies X+1)
	Big   bool
	Count int
	HP    int
	Group int // current DEF animation group being shown
	Frame int // current frame inside Group
}

// Event is one discrete animation cue emitted by the battle core. It matches
// the scene JSON event shape so a fixed scene and a live core are
// interchangeable.
type Event = scene.Event

// Core is the adapter interface a T3 battle core implements to drive the
// unified viewport. Next advances the core by one beat (one model turn) and
// returns the new snapshot plus the events it emitted for this beat.
type Core interface {
	Next(beat int) (Snapshot, []Event, error)
}

// ScriptedCore is the deterministic stand-in core used until T3 lands. It
// replays the scene's fixed event list if present, otherwise a script derived
// from the seed (same seed 424242 reproduces the same frames).
type ScriptedCore struct {
	seed   int
	events []Event
	order  []int // stack indices (side 0 = hero stacks)
}

// NewScriptedCore builds the fixed-scene core.
func NewScriptedCore(s *scene.Scene) *ScriptedCore {
	c := &ScriptedCore{seed: s.Seed, events: append([]Event(nil), s.Events...)}
	for i := range s.Stacks {
		c.order = append(c.order, i)
	}
	return c
}

// Events returns the full event sequence the core will emit (for inspection).
func (c *ScriptedCore) Events() []Event { return c.events }

// DefaultEvents builds the deterministic fixed script: for each stack in order
// (attacker 0 first), one attack cue followed by the defender's hit cue, then
// a move cue, and finally a death cue for the last attacker. It is stable for
// a given seed (index rotation derived from seed % len).
func DefaultEvents(n int, seed int) []Event {
	if n == 0 {
		return nil
	}
	rot := seed % n
	if rot < 0 {
		rot = -rot
	}
	ev := make([]Event, 0, n*3+1)
	for i := 0; i < n; i++ {
		a := (i + rot) % n
		t := (a + 1) % n
		ev = append(ev, Event{Kind: "attack", Actor: a, Target: t, Frames: 6})
		ev = append(ev, Event{Kind: "hit", Actor: t, Target: t, Frames: 4})
	}
	for i := 0; i < n; i++ {
		ev = append(ev, Event{Kind: "move", Actor: i, Target: (i + 1) % n, Frames: 6})
	}
	ev = append(ev, Event{Kind: "death", Actor: n - 1, Target: n - 1, Frames: 6})
	return ev
}
