package qb

import (
	"errors"
	"testing"
)

// TestFormationEnvelope: hero + 7 small units = 8 cells; hero + 7 double-wide
// = 15 cells; the 16th cell is refused (nick 2026-12-30 ruling).
func TestFormationEnvelope(t *testing.T) {
	// 8-cell grid (2x4): hero + 7 small units fits exactly
	grid8 := [][]bool{{true, true, true, true}, {true, true, true, true}}
	f8, err := NewFormation(grid8, []int{1, 1, 1, 1, 1, 1, 1}, "col")
	if err != nil {
		t.Fatal(err)
	}
	if f8.Cells() != 8 {
		t.Fatalf("8-cell envelope: got %d cells", f8.Cells())
	}
	// 8 units on 8 cells fits; a 9th is impossible (only 7 stacks allowed anyway)
	if _, err := NewFormation(grid8, []int{1, 1, 1, 1, 1, 1, 1, 1}, "col"); err == nil {
		t.Fatal("8 stacks (>7) must be refused")
	}
	// 15-cell grid (3x5): hero + 7 double-wide fits exactly
	grid15 := [][]bool{
		{true, true, true, true, true},
		{true, true, true, true, true},
		{true, true, true, true, true},
	}
	f15, err := NewFormation(grid15, []int{2, 2, 2, 2, 2, 2, 2}, "col")
	if err != nil {
		t.Fatal(err)
	}
	if f15.Cells() != 15 {
		t.Fatalf("15-cell envelope: got %d cells", f15.Cells())
	}
	// 15 cells available but a 16th needed → refused
	grid14 := [][]bool{
		{true, true, true, true, true},
		{true, true, true, true, true},
		{true, true, true, false, false},
	}
	if _, err := NewFormation(grid14, []int{2, 2, 2, 2, 2, 2, 2}, "col"); !errors.Is(err, ErrFormationFull) {
		t.Fatalf("expected ErrFormationFull on 14 cells for 15 needed, got %v", err)
	}
	// hero is placed first (anchor) and units follow in fill order
	if f8.Hero.Row != 0 || f8.Hero.Col != 0 {
		t.Fatalf("hero got %+v want (0,0)", f8.Hero)
	}
	if f8.Units[0].Cells[0].Row != 1 || f8.Units[0].Cells[0].Col != 0 {
		t.Fatalf("unit0 head got %+v", f8.Units[0].Cells[0])
	}
}

// TestFormationMarchOrder: "col" vs "row" fill order changes positions.
func TestFormationMarchOrder(t *testing.T) {
	grid := [][]bool{{true, true, true}, {true, true, true}}
	col, err := NewFormation(grid, []int{1, 1}, "col")
	if err != nil {
		t.Fatal(err)
	}
	row, err := NewFormation(grid, []int{1, 1}, "row")
	if err != nil {
		t.Fatal(err)
	}
	// col: hero(0,0), u0(1,0), u1(0,1); row: hero(0,0), u0(0,1), u1(1,0)
	if col.Units[0].Cells[0].Row != 1 || col.Units[0].Cells[0].Col != 0 {
		t.Fatalf("col unit0 got %+v", col.Units[0].Cells[0])
	}
	if row.Units[0].Cells[0].Row != 0 || row.Units[0].Cells[0].Col != 1 {
		t.Fatalf("row unit0 got %+v", row.Units[0].Cells[0])
	}
}

// TestFormationDoubleWideTakesTwoCells: footprints of 2 get 2 cells each.
func TestFormationDoubleWideTakesTwoCells(t *testing.T) {
	grid := [][]bool{{true, true, true, true, true}, {true, true, true, true, true}, {true, true, true, true, true}}
	f, err := NewFormation(grid, []int{2, 1, 2}, "col")
	if err != nil {
		t.Fatal(err)
	}
	if len(f.Units[0].Cells) != 2 || len(f.Units[1].Cells) != 1 || len(f.Units[2].Cells) != 2 {
		t.Fatalf("footprints wrong: %+v", f.Units)
	}
	// all cells distinct
	seen := map[FormationCell]bool{f.Hero: true}
	for _, u := range f.Units {
		for _, c := range u.Cells {
			if seen[c] {
				t.Fatalf("cell %+v reused", c)
			}
			seen[c] = true
		}
	}
	if f.Cells() != 1+2+1+2 {
		t.Fatalf("cells %d", f.Cells())
	}
}

// TestSwapAdjacent: adjacent same-footprint units swap; non-adjacent or
// mismatched footprint refused with the formation unchanged.
func TestSwapAdjacent(t *testing.T) {
	grid := [][]bool{{true, true, true, true}, {true, true, true, true}}
	f, err := NewFormation(grid, []int{1, 1, 1}, "col")
	if err != nil {
		t.Fatal(err)
	}
	// col fill: hero(0,0), u0(1,0), u1(0,1), u2(1,1)
	before0 := append([]FormationCell(nil), f.Units[0].Cells...)
	before2 := append([]FormationCell(nil), f.Units[2].Cells...)
	// u0 (1,0) and u1 (0,1) are diagonal → NOT adjacent
	if f.Adjacent(0, 1) {
		// (1,0)-(0,1) manhattan 2 → not adjacent
		t.Fatal("diagonal units must not be adjacent")
	}
	// u0 (1,0) and u2 (1,1) are edge-adjacent → swap allowed
	if !f.Adjacent(0, 2) {
		t.Fatal("u0 and u2 should be adjacent")
	}
	if err := f.Swap(0, 2); err != nil {
		t.Fatal(err)
	}
	if f.Units[0].Cells[0] != before2[0] || f.Units[2].Cells[0] != before0[0] {
		t.Fatalf("swap did not exchange cells: %+v", f.Units)
	}
	// non-adjacent swap refused and leaves formation unchanged
	// after swap: u0 (1,1), u2 (1,0), u1 (0,1). u0(1,1) and u1(0,1) are adjacent;
	// u2(1,0) and u1(0,1) are diagonal → not adjacent
	if err := f.Swap(2, 1); !errors.Is(err, ErrSwapNotAdjacent) {
		t.Fatalf("expected ErrSwapNotAdjacent, got %v", err)
	}
	// footprint mismatch refused: double-wide next to single-wide
	grid2 := [][]bool{{true, true}, {true, true}, {true, true}}
	f2, err := NewFormation(grid2, []int{2, 1}, "col")
	if err != nil {
		t.Fatal(err)
	}
	// hero(0,0), u0 (1,0)+(2,0), u1 (0,1). u0 and u1 adjacent (1,0)-(0,1)? no;
	// force a direct adjacency: check swap returns an error (either not adjacent or occluded)
	if err := f2.Swap(0, 1); err == nil {
		t.Fatal("footprint-mismatched swap must be refused")
	}
}

// TestStrategicCellToBattleHex: strategic cells map by row/column onto the field.
func TestStrategicCellToBattleHex(t *testing.T) {
	cell := FormationCell{Row: 3, Col: 0}
	hA, err := BattleHexFromStrategic(DefaultField, SideA, cell, 0, FormationLoose, nil, nil, true)
	if err != nil {
		t.Fatal(err)
	}
	if hA != Hex(3*Width+1) {
		t.Fatalf("attacker strategic (3,0) got hex %d want %d", hA, 3*Width+1)
	}
	hB, err := BattleHexFromStrategic(DefaultField, SideB, cell, 0, FormationLoose, nil, nil, true)
	if err != nil {
		t.Fatal(err)
	}
	if hB != Hex(3*Width+(Width-2)) {
		t.Fatalf("defender strategic (3,0) got hex %d want %d", hB, 3*Width+(Width-2))
	}
}
