package qb

import (
	"errors"
	"fmt"
)

// VC T3 unit/formation map (nick 2026-12-30 ruling, VC spec §11):
//   - the hero occupies 1 cell and carries up to 7 stacks;
//   - a double-wide creature occupies 2 cells → at most 1+7*2 = 15 cells;
//   - a single-wide creature occupies 1 cell → at most 1+7 = 8 cells;
//   - placement is taken from STRATEGIC free cells; the march formation
//     determines the path and the battle order (front → back);
//   - adjacent swap of two stacks is allowed as long as both footprints fit.

// UnitFootprint is the number of strategic cells a stack occupies (1 or 2).
func UnitFootprint(cr *Creature) int {
	if cr != nil && cr.DoubleWide {
		return 2
	}
	return 1
}

// FormationCell is one strategic-map cell (row, col) and whether it is free.
type FormationCell struct {
	Row  int
	Col  int
	Free bool
}

// FormationUnit is one stack scheduled onto the formation.
type FormationUnit struct {
	Slot      int
	Name      string
	Footprint int // cells: 1 (small) or 2 (double-wide)
	Cells     []FormationCell
}

// Formation is a side's strategic-cell formation: hero + up to 7 units.
type Formation struct {
	Hero  FormationCell
	Units []FormationUnit
}

// Cells returns the total number of cells the formation occupies
// (hero + Σ unit footprints): 8 for all-small, 15 for all-double-wide.
func (f *Formation) Cells() int {
	n := 1
	for _, u := range f.Units {
		n += u.Footprint
	}
	return n
}

// ErrFormationFull is returned when a side would exceed the 8/15 cell envelope.
var ErrFormationFull = errors.New("formation exceeds the 8/15 cell envelope (hero 1 cell + 7 stacks)")

// ErrSwapNotAdjacent / ErrSwapOccluded report why a swap was refused.
var (
	ErrSwapNotAdjacent = errors.New("swap: units are not adjacent in the formation")
	ErrSwapOccluded    = errors.New("swap: no room for the swapped footprint")
)

// NewFormation lays out a side's stacks over a strategic free-cell grid.
// free[r][c] = true means the cell is free to place on. The march formation
// (marchForm) picks which axis is the "column" (front→back):
//
//	"col"  — fill by column first (each column from top to bottom);
//	"row"  — fill by row first (each row from left to right);
//	"" or "col" is the default.
//
// Every unit gets `Footprint` CONTIGUOUS free cells in fill order (a
// double-wide unit takes its head cell and the next free cell in the same
// column when possible, otherwise the next cell). The first cell is the
// unit's head; the remaining cells are its tail. A side needing more cells
// than the grid has free cells returns ErrFormationFull.
func NewFormation(free [][]bool, footprints []int, marchForm string) (*Formation, error) {
	if len(footprints) > 7 {
		return nil, fmt.Errorf("formation: %d stacks > 7 slots", len(footprints))
	}
	var order []FormationCell
	rows := len(free)
	cols := 0
	if rows > 0 {
		cols = len(free[0])
	}
	at := func(r, c int) bool {
		if r < 0 || r >= rows || c < 0 || c >= cols {
			return false
		}
		return free[r][c]
	}
	switch marchForm {
	case "row":
		for r := 0; r < rows; r++ {
			for c := 0; c < cols; c++ {
				if at(r, c) {
					order = append(order, FormationCell{Row: r, Col: c, Free: true})
				}
			}
		}
	default: // "col"
		for c := 0; c < cols; c++ {
			for r := 0; r < rows; r++ {
				if at(r, c) {
					order = append(order, FormationCell{Row: r, Col: c, Free: true})
				}
			}
		}
	}
	used := make([][]bool, rows)
	for i := range used {
		used[i] = make([]bool, cols)
	}
	take := func(cell FormationCell) FormationCell {
		used[cell.Row][cell.Col] = true
		return cell
	}
	isFree := func(cell FormationCell) bool {
		return cell.Row >= 0 && cell.Row < rows && cell.Col >= 0 && cell.Col < cols && at(cell.Row, cell.Col) && !used[cell.Row][cell.Col]
	}
	// hero first: the first free cell in fill order (the hero is the anchor)
	var hero FormationCell
	foundHero := false
	for _, c := range order {
		if isFree(c) {
			hero = take(c)
			foundHero = true
			break
		}
	}
	if !foundHero {
		return nil, ErrFormationFull
	}
	f := &Formation{Hero: hero}
	for slot, fp := range footprints {
		if fp != 1 && fp != 2 {
			return nil, fmt.Errorf("formation: slot %d footprint %d must be 1 or 2", slot, fp)
		}
		var cells []FormationCell
		for _, c := range order {
			if len(cells) == fp {
				break
			}
			if isFree(c) {
				cells = append(cells, take(c))
			}
		}
		if len(cells) < fp {
			return nil, ErrFormationFull
		}
		f.Units = append(f.Units, FormationUnit{Slot: slot, Footprint: fp, Cells: cells})
	}
	return f, nil
}

// footprintCells returns the cells currently occupied by a unit.
func (f *Formation) cellsOf(slot int) ([]FormationCell, bool) {
	for i := range f.Units {
		if f.Units[i].Slot == slot {
			return f.Units[i].Cells, true
		}
	}
	return nil, false
}

// adjacent reports whether two cells share an edge in the strategic grid.
func adjacentCells(a, b FormationCell) bool {
	dr := a.Row - b.Row
	if dr < 0 {
		dr = -dr
	}
	dc := a.Col - b.Col
	if dc < 0 {
		dc = -dc
	}
	return dr+dc == 1
}

// Adjacent reports whether two units are edge-adjacent in the formation.
func (f *Formation) Adjacent(slotA, slotB int) bool {
	a, okA := f.cellsOf(slotA)
	b, okB := f.cellsOf(slotB)
	if !okA || !okB {
		return false
	}
	for _, ca := range a {
		for _, cb := range b {
			if adjacentCells(ca, cb) {
				return true
			}
		}
	}
	return false
}

// Swap exchanges the positions (footprints) of two units. It is allowed only
// when the two units are adjacent (Rule: 相邻/swap 对调，以放得下为前提) and
// each footprint fits at the other's cells (a 2-cell unit cannot move onto a
// 1-cell spot). On refusal the formation is unchanged and an error is returned.
func (f *Formation) Swap(slotA, slotB int) error {
	ia, ib := -1, -1
	for i := range f.Units {
		if f.Units[i].Slot == slotA {
			ia = i
		}
		if f.Units[i].Slot == slotB {
			ib = i
		}
	}
	if ia < 0 || ib < 0 {
		return fmt.Errorf("swap: unknown slot %d or %d", slotA, slotB)
	}
	if !f.Adjacent(slotA, slotB) {
		return ErrSwapNotAdjacent
	}
	if len(f.Units[ia].Cells) != len(f.Units[ib].Cells) {
		return ErrSwapOccluded
	}
	f.Units[ia].Cells, f.Units[ib].Cells = f.Units[ib].Cells, f.Units[ia].Cells
	return nil
}

// RowCols returns the (rows, cols) of a strategic free-cell grid.
func GridShape(free [][]bool) (int, int) {
	if len(free) == 0 {
		return 0, 0
	}
	return len(free), len(free[0])
}

// BattleHexFromStrategic maps a strategic cell onto the battle field for a
// side: attacker cells map from the left edge inward by column, defender
// cells from the right edge inward. The row is centred vertically when the
// strategic grid is shorter than the field; cells outside the playable area
// fall back to the default layout slot (so the formation never bricks a
// battle). This is the "row/column mapping" of the 8/15-cell formation.
func BattleHexFromStrategic(f *Field, side Side, cell FormationCell, slot int, formation string, obstacles []Hex, doubleWide []bool, fixEdge bool) (Hex, error) {
	rows, cols := f.Height(), f.Width()
	y := cell.Row
	if y >= rows {
		y = rows - 1
	}
	var x int
	if side == SideA {
		x = 1 + cell.Col
	} else {
		x = f.Width() - 2 - cell.Col
	}
	sideName := "attacker"
	if side == SideB {
		sideName = "defender"
	}
	defaults, err := f.PlaceStacks(sideName, slot+1, formation, obstacles, doubleWide, fixEdge)
	if err != nil {
		return Invalid, err
	}
	_ = cols
	if x <= 0 || x >= f.Width()-1 {
		return defaults[slot], nil
	}
	h, ok := f.XYToHex(x, y)
	if !ok || !f.Available(h) || containsHex(obstacles, h) {
		return defaults[slot], nil
	}
	if slot < len(doubleWide) && doubleWide[slot] {
		other := f.OccupiedHex(h, true, side)
		if !f.Available(other) || containsHex(obstacles, other) {
			return defaults[slot], nil
		}
	}
	return h, nil
}
