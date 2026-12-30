// Package qb is VC's clean-room Quick Battle core: scenario JSON, hex field,
// turn state, actions, the 11+11 factor damage formula (deterministic and
// random modes), victory, formation maps (8/15 cells + strategic slots + swap)
// and a replaceable AI strategy interface.
//
// Clean-room: this package imports nothing from VCMI (GPL) and nothing from
// gohe; the creature table is the same data snapshot (sha256 recorded in
// creatures.json.sha256) so results can be compared scenario by scenario.
package qb

import "errors"

// Field defaults (VCMI 17x11 battlefield).
const (
	Width  = 17
	Height = 11
	Size   = Width * Height
)

// Hex is a linear battlefield index: hex = x + y*Width. Invalid = -1.
type Hex int

const Invalid Hex = -1

// Dir is the odd-r offset hex direction.
type Dir int

const (
	TopLeft Dir = iota
	TopRight
	Right
	BottomRight
	BottomLeft
	Left
	Top
	Bottom
	None Dir = -1
)

// HexagonalDirections are the six neighbour directions.
var HexagonalDirections = [...]Dir{TopLeft, TopRight, Right, BottomRight, BottomLeft, Left}

// Side is 0 = attacker (A), 1 = defender (B).
type Side int

const (
	SideA Side = 0
	SideB Side = 1
)

// Accessibility classes.
const (
	AccAccessible = 0
	AccSideColumn = 1
	AccAliveStack = 2
	AccObstacle   = 3
	AccGate       = 5
)

// InfiniteDist marks unreachable hexes in a distance array.
const InfiniteDist = 1000000

// ErrInvalidField wraps every invalid-size error.
var ErrInvalidField = errors.New("invalid battlefield size")

// Field is a battlefield geometry (17x11 by default; other odd widths >=5 and
// heights >=3 are accepted with a scaled layout table).
type Field struct {
	w, h    int
	neigh   [][]Hex
	layouts map[string][][]Hex
}

// Geometry is a battlefield size; zeros mean the 17x11 default.
type Geometry struct {
	Width  int `json:"width,omitempty"`
	Height int `json:"height,omitempty"`
}

// Resolve fills zero values with the default.
func (g Geometry) Resolve() Geometry {
	if g.Width == 0 {
		g.Width = Width
	}
	if g.Height == 0 {
		g.Height = Height
	}
	return g
}

// NewField validates the geometry and builds the neighbour table.
func NewField(g Geometry) (*Field, error) {
	r := g.Resolve()
	if r.Width < 5 || r.Width%2 == 0 {
		return nil, errors.New("invalid battlefield size: width must be odd and >= 5")
	}
	if r.Height < 3 {
		return nil, errors.New("invalid battlefield size: height must be >= 3")
	}
	if r.Width*r.Height > 4096 {
		return nil, errors.New("invalid battlefield size: too many hexes")
	}
	f := &Field{w: r.Width, h: r.Height}
	f.neigh = make([][]Hex, f.w*f.h)
	for i := range f.neigh {
		h := Hex(i)
		var out []Hex
		for _, d := range HexagonalDirections {
			if n, ok := f.MoveInDirection(h, d, true); ok && f.Available(n) && !containsHex(out, n) {
				out = append(out, n)
			}
		}
		f.neigh[i] = out
	}
	if r.Width == Width && r.Height == Height {
		f.layouts = defaultLayouts17x11
	} else {
		f.layouts = scaledLayouts(f)
	}
	return f, nil
}

// DefaultField is the 17x11 field.
var DefaultField = mustField(Geometry{})

func mustField(g Geometry) *Field {
	f, err := NewField(g)
	if err != nil {
		panic(err)
	}
	return f
}

// Width, Height, Size report the field dimensions.
func (f *Field) Width() int  { return f.w }
func (f *Field) Height() int { return f.h }
func (f *Field) Size() int   { return f.w * f.h }

// Valid reports 0 <= h < size.
func (f *Field) Valid(h Hex) bool { return h >= 0 && int(h) < f.w*f.h }

// X, Y decode the linear index.
func (f *Field) X(h Hex) int { return int(h) % f.w }
func (f *Field) Y(h Hex) int { return int(h) / f.w }

// Available reports a valid hex not in the first or last column.
func (f *Field) Available(h Hex) bool {
	return f.Valid(h) && f.X(h) > 0 && f.X(h) < f.w-1
}

// XYToHex converts (x, y) to a Hex.
func (f *Field) XYToHex(x, y int) (Hex, bool) {
	if x < 0 || x >= f.w || y < 0 || y >= f.h {
		return Invalid, false
	}
	return Hex(x + y*f.w), true
}

// MoveInDirection steps one hex in direction d (odd-r layout, odd rows shifted right).
func (f *Field) MoveInDirection(h Hex, d Dir, mustBeValid bool) (Hex, bool) {
	x, y := f.X(h), f.Y(h)
	odd := y%2 == 1
	var nx, ny int
	switch d {
	case TopLeft:
		nx = x
		if odd {
			nx = x - 1
		}
		ny = y - 1
	case TopRight:
		nx = x + 1
		if odd {
			nx = x
		}
		ny = y - 1
	case Right:
		nx, ny = x+1, y
	case BottomRight:
		nx = x + 1
		if odd {
			nx = x
		}
		ny = y + 1
	case BottomLeft:
		nx = x
		if odd {
			nx = x - 1
		}
		ny = y + 1
	case Left:
		nx, ny = x-1, y
	case None:
		return h, true
	default:
		return Invalid, false
	}
	if nx < 0 || nx >= f.w || ny < 0 || ny >= f.h {
		if mustBeValid {
			return Invalid, false
		}
	}
	return Hex(nx + ny*f.w), true
}

// Distance is the odd-r cube distance between two hexes.
func (f *Field) Distance(a, b Hex) int {
	y1, y2 := f.Y(a), f.Y(b)
	x1 := f.X(a) + y1/2
	x2 := f.X(b) + y2/2
	xd, yd := x2-x1, y2-y1
	if (xd >= 0 && yd >= 0) || (xd < 0 && yd < 0) {
		if abs(xd) > abs(yd) {
			return abs(xd)
		}
		return abs(yd)
	}
	return abs(xd) + abs(yd)
}

func abs(v int) int {
	if v < 0 {
		return -v
	}
	return v
}

func containsHex(list []Hex, h Hex) bool {
	for _, v := range list {
		if v == h {
			return true
		}
	}
	return false
}

// MutualPosition is the direction from hex1 to hex2 (None if not adjacent).
func (f *Field) MutualPosition(hex1, hex2 Hex) Dir {
	for _, d := range HexagonalDirections {
		if n, ok := f.MoveInDirection(hex1, d, true); ok && n == hex2 {
			return d
		}
	}
	return None
}

// NeighbouringTiles are the valid AND available neighbours.
func (f *Field) NeighbouringTiles(h Hex) []Hex {
	if !f.Valid(h) {
		return nil
	}
	return f.neigh[h]
}

// OccupiedHex is the second hex of a double-wide stack (attacker head-1,
// defender head+1).
func (f *Field) OccupiedHex(pos Hex, doubleWide bool, side Side) Hex {
	if !doubleWide {
		return Invalid
	}
	if side == SideA {
		return pos - 1
	}
	return pos + 1
}

// UnitHexes are all hexes a stack at pos occupies.
func (f *Field) UnitHexes(pos Hex, doubleWide bool, side Side) []Hex {
	if !f.Valid(pos) {
		return nil
	}
	if !doubleWide {
		return []Hex{pos}
	}
	other := f.OccupiedHex(pos, true, side)
	if !f.Valid(other) {
		return []Hex{pos}
	}
	return []Hex{pos, other}
}

// SurroundingHexes are the hexes adjacent to the stack's footprint.
func (f *Field) SurroundingHexes(pos Hex, doubleWide bool, side Side) []Hex {
	if !doubleWide {
		return f.NeighbouringTiles(pos)
	}
	push := func(lst []Hex, d Dir, base Hex) []Hex {
		if n, ok := f.MoveInDirection(base, d, false); ok && f.Available(n) && !containsHex(lst, n) {
			return append(lst, n)
		}
		return lst
	}
	var out []Hex
	if side == SideA {
		other := pos - 1
		for _, d := range []Dir{TopLeft, TopRight, Right, BottomRight, BottomLeft} {
			out = push(out, d, pos)
		}
		for _, d := range []Dir{BottomLeft, Left, TopLeft} {
			out = push(out, d, other)
		}
		return out
	}
	other := pos + 1
	out = push(out, TopLeft, pos)
	for _, d := range []Dir{TopLeft, TopRight, Right, BottomRight, BottomLeft} {
		out = push(out, d, other)
	}
	for _, d := range []Dir{BottomLeft, Left} {
		out = push(out, d, pos)
	}
	return out
}

// IsHexInFront reports whether testHex is in front of hex1 for side.
func (f *Field) IsHexInFront(hex1, testHex Hex, side Side) bool {
	m := f.MutualPosition(hex1, testHex)
	right := m == BottomRight || m == TopRight || m == Right
	left := m == BottomLeft || m == TopLeft || m == Left
	if side == SideA {
		return right
	}
	return left
}

// IsToReverse reports whether an attacker at attackerPos strikes the defender's back.
func (f *Field) IsToReverse(attackerPos Hex, attackerSide Side, defenderPos Hex, defenderDW, attackerDW bool, defenderSide Side) bool {
	if !f.Valid(defenderPos) || !f.Valid(attackerPos) {
		return false
	}
	if f.IsHexInFront(attackerPos, defenderPos, attackerSide) {
		return false
	}
	defOther := defenderPos
	attOther := defenderPos
	if defenderDW {
		defOther = f.OccupiedHex(defenderPos, true, defenderSide)
		if f.IsHexInFront(attackerPos, defOther, attackerSide) {
			return false
		}
	}
	if attackerDW {
		attOther = f.OccupiedHex(attackerPos, true, attackerSide)
		if f.IsHexInFront(attOther, defenderPos, attackerSide) {
			return false
		}
	}
	if attackerDW && defenderDW && f.IsHexInFront(attOther, defOther, attackerSide) {
		return false
	}
	return true
}

// BaseAccessibility marks the two side columns.
func (f *Field) BaseAccessibility() []int {
	acc := make([]int, f.w*f.h)
	for y := 0; y < f.h; y++ {
		acc[y*f.w] = AccSideColumn
		acc[f.w-1+y*f.w] = AccSideColumn
	}
	return acc
}

// BuildAccessibility marks side columns, alive stacks and obstacles.
func (f *Field) BuildAccessibility(stackHexes, obstacles []Hex) []int {
	acc := f.BaseAccessibility()
	for _, h := range stackHexes {
		if f.Available(h) {
			acc[h] = AccAliveStack
		}
	}
	for _, h := range obstacles {
		if f.Valid(h) {
			acc[h] = AccObstacle
		}
	}
	return acc
}

func (f *Field) tileAccessible(acc []int, tile Hex, side Side) bool {
	if !f.Valid(tile) {
		return false
	}
	a := acc[tile]
	if a == AccAccessible {
		return true
	}
	return a == AccGate && side == SideB
}

// HexAccessible reports whether a stack (double-wide aware) may stand on tile.
func (f *Field) HexAccessible(acc []int, tile Hex, doubleWide bool, side Side) bool {
	if !f.Valid(tile) || !f.tileAccessible(acc, tile, side) {
		return false
	}
	if doubleWide {
		other := f.OccupiedHex(tile, true, side)
		if !f.Valid(other) || !f.tileAccessible(acc, other, side) {
			return false
		}
	}
	return true
}

// Reachability is a BFS (ground) or hex-distance (flying) distance array from start.
func (f *Field) Reachability(acc []int, start Hex, doubleWide bool, side Side, flying bool, known []Hex) (dist []int, pred []Hex) {
	dist = make([]int, f.w*f.h)
	pred = make([]Hex, f.w*f.h)
	for i := range dist {
		dist[i] = InfiniteDist
		pred[i] = Invalid
	}
	if !f.Valid(start) {
		return dist, pred
	}
	if known == nil {
		known = f.UnitHexes(start, doubleWide, side)
	}
	if flying {
		for i := range dist {
			if f.HexAccessible(acc, Hex(i), doubleWide, side) {
				pred[i] = start
				dist[i] = f.Distance(start, Hex(i))
			}
		}
		return dist, pred
	}
	dist[start] = 0
	q := []Hex{start}
	for len(q) > 0 {
		cur := q[0]
		q = q[1:]
		if f.inObstacle(acc, cur, doubleWide, side, known) {
			continue
		}
		cost := dist[cur] + 1
		for _, nb := range f.NeighbouringTiles(cur) {
			if f.HexAccessible(acc, nb, doubleWide, side) && cost < dist[nb] {
				q = append(q, nb)
				dist[nb] = cost
				pred[nb] = cur
			}
		}
	}
	return dist, pred
}

func (f *Field) inObstacle(acc []int, h Hex, doubleWide bool, side Side, known []Hex) bool {
	for _, u := range f.UnitHexes(h, doubleWide, side) {
		if containsHex(known, u) {
			continue
		}
		if acc[u] != AccAccessible && !(acc[u] == AccGate && side == SideB) {
			return true
		}
	}
	return false
}

// AvailableHexes filters a distance array to hexes within speed.
func (f *Field) AvailableHexes(dist []int, speed int) []Hex {
	var out []Hex
	for i := 0; i < len(dist) && i < f.w*f.h; i++ {
		if dist[i] < InfiniteDist && dist[i] <= speed {
			out = append(out, Hex(i))
		}
	}
	return out
}

// IsMeleeAttackPossible reports whether a stack at attackerPos can melee-engage
// a defender at defenderPos.
func (f *Field) IsMeleeAttackPossible(attackerPos Hex, attackerDW bool, attackerSide Side, defenderPos Hex, defenderDW bool, defenderSide Side) bool {
	if !f.Valid(attackerPos) || !f.Valid(defenderPos) {
		return false
	}
	att := f.UnitHexes(attackerPos, attackerDW, attackerSide)
	def := f.UnitHexes(defenderPos, defenderDW, defenderSide)
	for _, d := range def {
		if containsHex(att, d) {
			return false
		}
	}
	attackable := f.SurroundingHexes(attackerPos, attackerDW, attackerSide)
	for _, d := range def {
		if containsHex(attackable, d) {
			return true
		}
	}
	return false
}

// Formation names.
const (
	FormationLoose = "loose"
	FormationTight = "tight"
)

// defaultLayouts17x11 is the VCMI gameConfig.json layouts.default table (7 slots each).
var defaultLayouts17x11 = map[string][][]Hex{
	"attacker/loose": {{86}, {35, 137}, {35, 86, 137}, {1, 69, 103, 171}, {1, 35, 86, 137, 171}, {1, 35, 69, 103, 137, 171}, {1, 35, 69, 86, 103, 137, 171}},
	"attacker/tight": {{86}, {69, 103}, {69, 86, 103}, {35, 69, 103, 137}, {35, 69, 86, 103, 137}, {1, 35, 69, 103, 137, 171}, {1, 35, 69, 86, 103, 137, 171}},
	"defender/loose": {{100}, {49, 151}, {49, 100, 151}, {15, 83, 117, 185}, {15, 49, 100, 151, 185}, {15, 49, 83, 117, 151, 185}, {15, 49, 83, 100, 117, 151, 185}},
	"defender/tight": {{100}, {83, 117}, {83, 100, 117}, {49, 83, 117, 151}, {49, 83, 100, 117, 151}, {15, 49, 83, 117, 151, 185}, {15, 49, 83, 100, 117, 151, 185}},
}

func scaledLayouts(f *Field) map[string][][]Hex {
	attX, defX := 1, f.w-2
	col := func(x, y int) Hex { h, _ := f.XYToHex(x, y); return h }
	flankR := attX + 1
	if flankR >= f.w-2 {
		flankR = attX
	}
	flankL := defX - 1
	if flankL <= 1 {
		flankL = defX
	}
	mk := func(x int, loose bool) [][]Hex {
		in, inn := 1, f.h-2
		top, bot, mid := 0, f.h-1, (f.h-1)/2
		l, r := flankL, flankR
		if x == attX {
			r = flankR
			l = flankL
		} else {
			l = flankL
			r = flankR
		}
		if loose {
			return [][]Hex{
				{col(x, mid)},
				{col(x, in), col(x, inn)},
				{col(x, in), col(x, mid), col(x, inn)},
				{col(r, top), col(x, in), col(x, mid), col(x, inn)},
				{col(r, top), col(x, in), col(x, mid), col(x, inn), col(x, bot)},
				{col(r, top), col(x, in), col(x, mid), col(x, inn), col(x, bot), col(l, bot)},
				{col(r, top), col(x, in), col(x, mid), col(x, inn), col(x, bot), col(l, bot), col(r, bot)},
			}
		}
		x2 := x + 1
		if x == defX {
			x2 = x - 1
		}
		return [][]Hex{
			{col(x, mid)},
			{col(x, in), col(x, inn)},
			{col(x, in), col(x, mid), col(x, inn)},
			{col(x, in), col(x, mid), col(x, inn), col(x2, inn)},
			{col(x, in), col(x, mid), col(x, inn), col(x2, inn), col(x2, in)},
			{col(x, in), col(x, mid), col(x, inn), col(x2, inn), col(x2, in), col(x, top)},
			{col(x, in), col(x, mid), col(x, inn), col(x2, inn), col(x2, in), col(x, top), col(x, bot)},
		}
	}
	return map[string][][]Hex{
		"attacker/loose": mk(attX, true),
		"attacker/tight": mk(attX, false),
		"defender/loose": mk(defX, true),
		"defender/tight": mk(defX, false),
	}
}

// DefaultPositions returns the count stack positions of a side's layout row.
func (f *Field) DefaultPositions(sideName string, count int, formation string) []Hex {
	if formation != FormationTight {
		formation = FormationLoose
	}
	table := f.layouts[sideName+"/"+formation]
	if count < 1 {
		count = 1
	}
	if count > len(table) {
		count = len(table)
	}
	return append([]Hex(nil), table[count-1]...)
}

// PlaceStacks returns the side's starting positions with obstacle/duplicate
// replacement (and, when fixEdge is true, the VCMI getClosestTile edge
// correction for a double-wide stack whose second hex would fall on a side
// column — VC spec §3.1 D2).
func (f *Field) PlaceStacks(sideName string, count int, formation string, obstacles []Hex, doubleWide []bool, fixEdge bool) ([]Hex, error) {
	base := f.DefaultPositions(sideName, count, formation)
	if len(obstacles) == 0 && !fixEdge {
		return base, nil
	}
	side := SideA
	if sideName == "defender" {
		side = SideB
	}
	if fixEdge {
		// VCMI getAvailableHex -> getClosestTile: a double-wide head whose
		// partner hex would fall on a side column/out of the field is nudged
		// one hex toward the interior (defender head 185 -> 184, attacker head 2 -> 1).
		for i, h := range base {
			if i >= len(doubleWide) || !doubleWide[i] || !f.Available(h) {
				continue
			}
			other := f.OccupiedHex(h, true, side)
			if f.Available(other) {
				continue
			}
			if side == SideB {
				if c := h - 1; f.Available(c) && f.Available(f.OccupiedHex(c, true, side)) {
					base[i] = c
				}
			} else {
				if c := h + 1; f.Available(c) && f.Available(f.OccupiedHex(c, true, side)) {
					base[i] = c
				}
			}
		}
	}
	if formation != FormationTight {
		formation = FormationLoose
	}
	// Candidates: the side's full layout, then a linear scan of free hexes.
	var cands []Hex
	for _, slots := range f.layouts[sideName+"/"+formation] {
		cands = append(cands, slots...)
	}
	for i := 0; i < f.w*f.h; i++ {
		if f.Available(Hex(i)) {
			cands = append(cands, Hex(i))
		}
	}
	used := map[Hex]bool{}
	out := make([]Hex, len(base))
	okFootprint := func(h Hex, dw bool) bool {
		if !f.Available(h) || used[h] || containsHex(obstacles, h) {
			return false
		}
		if dw {
			o := f.OccupiedHex(h, true, side)
			if !f.Available(o) || used[o] || containsHex(obstacles, o) {
				return false
			}
		}
		return true
	}
	for i, h := range base {
		dw := i < len(doubleWide) && doubleWide[i]
		bad := !okFootprint(h, dw)
		if !bad && len(obstacles) > 0 {
			// keep VCMI default when nothing touches an obstacle
		}
		if bad {
			repl := Invalid
			for _, c := range cands {
				if okFootprint(c, dw) {
					repl = c
					break
				}
			}
			if repl == Invalid {
				return nil, errors.New("not enough free hexes for stacks")
			}
			h = repl
		}
		out[i] = h
		used[h] = true
		if dw {
			used[f.OccupiedHex(h, true, side)] = true
		}
	}
	return out, nil
}
