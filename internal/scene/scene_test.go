package scene

import (
	"encoding/json"
	"strings"
	"testing"

	"vc/internal/qb"
)

func baseScene() *Scene {
	// 8x6 region, all grass, hero + 7 stacks: 4 big (2 cells) + 3 small = 12
	// strategic cells (hero 1 + 11), <= 15 limit.
	return &Scene{
		Name: "test", Seed: 424242, Cols: 8, Rows: 6, Tile: 32,
		Terrain: make([]int, 8*6),
		Hero:    Hero{Name: "H", Def: "AH00_.def", X: 1, Y: 1},
		Stacks: []Stack{
			{Name: "a", Def: "CBKNIG.def", Big: true, X: 2, Y: 1},
			{Name: "b", Def: "CBKNIG.def", Big: true, X: 4, Y: 1},
			{Name: "c", Def: "CBKNIG.def", Big: false, X: 1, Y: 2},
			{Name: "d", Def: "CBKNIG.def", Big: false, X: 2, Y: 2},
			{Name: "e", Def: "CBKNIG.def", Big: false, X: 3, Y: 2},
			{Name: "f", Def: "CBKNIG.def", Big: true, X: 4, Y: 2},
			{Name: "g", Def: "CBKNIG.def", Big: true, X: 6, Y: 2},
		},
	}
}

func TestValidScene(t *testing.T) {
	s := baseScene()
	if err := s.Validate(); err != nil {
		t.Fatalf("valid scene rejected: %v", err)
	}
	if s.Cells() != 12 {
		t.Fatalf("cells = %d, want 12", s.Cells())
	}
	if s.ViewCols != s.Cols || s.ViewRows != s.Rows {
		t.Fatalf("default viewport = %dx%d", s.ViewCols, s.ViewRows)
	}
}

func TestSevenBigIsFifteenCells(t *testing.T) {
	s := baseScene()
	// Replace with 7 big stacks placed on distinct rows -> 1 + 14 = 15 cells.
	s.Cols, s.Rows = 10, 10
	s.Terrain = make([]int, 100)
	s.Hero = Hero{Def: "AH00_.def", X: 0, Y: 0}
	s.Stacks = nil
	for i := 0; i < 7; i++ {
		s.Stacks = append(s.Stacks, Stack{Name: "big", Def: "D.def", Big: true, X: 1, Y: i + 1})
	}
	if err := s.Validate(); err != nil {
		t.Fatalf("hero + 7 big should be valid (15 cells): %v", err)
	}
	if s.Cells() != 15 {
		t.Fatalf("cells = %d, want 15", s.Cells())
	}
}

func TestRejectsOverlap(t *testing.T) {
	s := baseScene()
	// big unit at (2,1) occupies (2,1),(3,1); put another at (3,1)
	s.Stacks[0].X, s.Stacks[0].Y = 2, 1
	s.Stacks[1].X, s.Stacks[1].Y = 3, 1
	if err := s.Validate(); err == nil {
		t.Fatal("expected overlap error (second big cell of stack a vs stack b)")
	}
}

func TestRejectsHeroOverlap(t *testing.T) {
	s := baseScene()
	s.Stacks[0].X, s.Stacks[0].Y = 1, 1 // hero cell
	if err := s.Validate(); err == nil || !strings.Contains(err.Error(), "overlaps") {
		t.Fatalf("expected hero overlap error, got %v", err)
	}
}

func TestRejectsBlockedCell(t *testing.T) {
	s := baseScene()
	s.Terrain[1*8+1] = TerrainWater
	if err := s.Validate(); err == nil {
		t.Fatal("expected blocked hero cell error")
	}
	s = baseScene()
	s.Blocked = make([]int, 48)
	s.Blocked[2*8+2] = 1
	if err := s.Validate(); err == nil {
		t.Fatal("expected blocked stack cell error")
	}
}

func TestRejectsMoreThanSevenStacks(t *testing.T) {
	s := baseScene()
	s.Cols, s.Rows = 12, 12
	s.Terrain = make([]int, 144)
	s.Stacks = nil
	for i := 0; i < 8; i++ {
		s.Stacks = append(s.Stacks, Stack{Name: "x", Def: "D.def", Big: false, X: i, Y: 5})
	}
	if err := s.Validate(); err == nil || !strings.Contains(err.Error(), "7-army") {
		t.Fatalf("expected >7 stacks error, got %v", err)
	}
}

func TestRejectsBigUnitOutOfBounds(t *testing.T) {
	s := baseScene()
	s.Stacks[0].X, s.Stacks[0].Y = 7, 1 // x+1 = 8 out of range -> blocked
	if err := s.Validate(); err == nil {
		t.Fatal("expected out-of-bounds big unit error")
	}
}

func TestRejectsViewLargerThanRegion(t *testing.T) {
	s := baseScene()
	s.ViewCols, s.ViewRows = 9, 6
	if err := s.Validate(); err == nil {
		t.Fatal("expected viewport-too-large error")
	}
}

func TestJSONRoundTrip(t *testing.T) {
	s := baseScene()
	b, err := json.Marshal(s)
	if err != nil {
		t.Fatal(err)
	}
	s2, err := Parse(b)
	if err != nil {
		t.Fatalf("Parse(roundtrip): %v", err)
	}
	if s2.Seed != 424242 || len(s2.Stacks) != 7 || s2.Hero.X != 1 {
		t.Fatalf("roundtrip mismatch: %+v", s2)
	}
}

// --- C4: every scene must carry the same big flag as the VCMI doubleWide
// truth source (internal/qb/creatures.json double_wide). ---

func TestCrusaderIsSmallPegasusIsBigMageIsSmall(t *testing.T) {
	tbl, err := qb.LoadTable()
	if err != nil {
		t.Fatalf("LoadTable: %v", err)
	}
	for key, want := range map[string]bool{"crusader": false, "pegasus": true, "mage": false} {
		c, err := tbl.ByNameOrID(key)
		if err != nil {
			t.Fatalf("ByNameOrID(%s): %v", key, err)
		}
		if c.DoubleWide != want {
			t.Fatalf("truth double_wide(%s) = %v, want %v", key, c.DoubleWide, want)
		}
	}
}

func TestRejectsBigMismatchAgainstTruth(t *testing.T) {
	s := baseScene()
	s.Stacks = []Stack{
		{Name: "Crusaders", Creature: "crusader", Def: "CBKNIG.def", Big: true, X: 2, Y: 1},
	}
	if err := s.Validate(); err == nil || !strings.Contains(err.Error(), "double_wide") {
		t.Fatalf("expected double_wide mismatch error (Crusaders big=true), got %v", err)
	}
	s.Stacks[0].Big = false
	if err := s.Validate(); err != nil {
		t.Fatalf("Crusaders big=false should validate: %v", err)
	}
	s = baseScene()
	s.Stacks = []Stack{{Name: "Pegasi", Creature: "pegasus", Def: "CPEGAS.def", Big: false, X: 2, Y: 1}}
	if err := s.Validate(); err == nil || !strings.Contains(err.Error(), "double_wide") {
		t.Fatalf("expected double_wide mismatch error (Pegasi big=false), got %v", err)
	}
	s.Stacks[0].Big = true
	if err := s.Validate(); err != nil {
		t.Fatalf("Pegasi big=true should validate: %v", err)
	}
	s = baseScene()
	s.Stacks = []Stack{{Name: "Mages", Creature: "mage", Def: "CAMAGE.def", Big: true, X: 2, Y: 1}}
	if err := s.Validate(); err == nil || !strings.Contains(err.Error(), "double_wide") {
		t.Fatalf("expected double_wide mismatch error (Mages big=true), got %v", err)
	}
}

func TestRejectsUnknownCreature(t *testing.T) {
	s := baseScene()
	s.Stacks = []Stack{{Name: "x", Creature: "nosuchcreature", Def: "D.def", Big: false, X: 2, Y: 1}}
	if err := s.Validate(); err == nil || !strings.Contains(err.Error(), "unknown creature") {
		t.Fatalf("expected unknown creature error, got %v", err)
	}
}

func TestCommittedScenesMatchTruth(t *testing.T) {
	for _, p := range []string{"../../scenes/unified-viewport-cpp-c3-424242.json", "../../scenes/unified-viewport-424242.json"} {
		s, err := Load(p)
		if err != nil {
			t.Fatalf("Load(%s): %v", p, err)
		}
		for i, st := range s.Stacks {
			if st.Creature == "" {
				t.Fatalf("%s stack %d (%s) has no creature", p, i, st.Name)
			}
		}
	}
}
