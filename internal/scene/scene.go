// Package scene defines the fixed driving scenario for the unified viewport
// demo and the battle-core adapter contract.
//
// A scene is a JSON document: a strategic-map region (terrain codes per tile
// plus blocked cells), the hero (1 cell) and its 7 army stacks placed on
// strategic free cells, each stack carrying a formation footprint (1 cell for
// small units, 2 cells for big ones — 7 big stacks is the 15-cell limit) and
// a sprite binding (battle DEF + animation groups). It optionally carries a
// battle-core event feed (same seed 424242) that drives battle animation
// clips. When no events are supplied the renderer falls back to a fixed,
// deterministic script derived from the seed.
package scene

import (
	"encoding/json"
	"fmt"
	"os"

	"vc/internal/qb"
)

// Tile codes of the strategic terrain layer.
const (
	TerrainDirt    = 0
	TerrainGrass   = 1
	TerrainWater   = 2
	TerrainSubter  = 3
	TerrainRock    = 4
	TerrainSwamp   = 5
	TerrainLava    = 6
	TerrainSand    = 7
	TerrainSnow    = 8
	TerrainRough   = 9
	TerrainRoad    = 10
	TerrainGold    = 11
	TerrainCrystal = 12
)

// TerrainNames maps the terrain code to the LOD DEF holding its 32x32 tiles.
var TerrainNames = map[int]string{
	TerrainDirt:    "DIRTTL.DEF",
	TerrainGrass:   "GRASTL.def",
	TerrainWater:   "Watrtl.def",
	TerrainSubter:  "Subbtl.def",
	TerrainRock:    "rocktl.def",
	TerrainSwamp:   "Swmptl.DEF",
	TerrainLava:    "Lavatl.def",
	TerrainSand:    "sandtl.def",
	TerrainSnow:    "Snowtl.def",
	TerrainRough:   "ROUGTL.def",
	TerrainRoad:    "DIRTTL.DEF",
	TerrainGold:    "DIRTTL.DEF",
	TerrainCrystal: "DIRTTL.DEF",
}

// Stack is one army stack: its strategic cell (x,y), whether the unit is big
// (2 cells: it also occupies x+1), its battle DEF and animation groups.
type Stack struct {
	Name     string   `json:"name"`
	Creature string   `json:"creature"`
	Def      string   `json:"def"`    // battle sprite DEF, e.g. CBKNIG.def
	Groups   []string `json:"groups"` // animation order: standing, move, attack, hit, death
	Big      bool     `json:"big"`    // true = 2-cell unit (15-cell limit with hero)
	X        int      `json:"x"`
	Y        int      `json:"y"`
	Count    int      `json:"count"`
}

// Hero occupies exactly one strategic cell and is drawn from a map hero DEF.
type Hero struct {
	Name string `json:"name"`
	Def  string `json:"def"`
	X    int    `json:"x"`
	Y    int    `json:"y"`
}

// Event is one battle-core animation cue (T3 adapter contract). Kind is one of
// attack, hit, move, death, idle. Actor/ Target index stacks (0-based).
type Event struct {
	Kind   string `json:"kind"`
	Actor  int    `json:"actor"`
	Target int    `json:"target"`
	Frames int    `json:"frames"`
}

// Scene is the whole driving document.
type Scene struct {
	Name     string  `json:"name"`
	Seed     int     `json:"seed"`
	Cols     int     `json:"cols"`      // strategic map region width (tiles)
	Rows     int     `json:"rows"`      // strategic map region height (tiles)
	ViewCols int     `json:"view_cols"` // viewport width in tiles (default = Cols)
	ViewRows int     `json:"view_rows"` // viewport height in tiles (default = Rows)
	Tile     int     `json:"tile"`      // screen size of one strategic tile (px)
	Terrain  []int   `json:"terrain"`   // row-major, length Cols*Rows
	Blocked  []int   `json:"blocked"`   // optional: 1 = impassable (water/object)
	HeroDef  string  `json:"hero_def"`  // map hero DEF fallback when Hero.Def empty
	Hero     Hero    `json:"hero"`
	Stacks   []Stack `json:"stacks"`
	Events   []Event `json:"events"` // optional battle-core feed
}

// Load reads a scene JSON file.
func Load(path string) (*Scene, error) {
	b, err := os.ReadFile(path)
	if err != nil {
		return nil, err
	}
	return Parse(b)
}

// Parse decodes a scene JSON document and validates it.
func Parse(b []byte) (*Scene, error) {
	s := &Scene{}
	if err := json.Unmarshal(b, s); err != nil {
		return nil, fmt.Errorf("scene: %w", err)
	}
	if err := s.Validate(); err != nil {
		return nil, err
	}
	return s, nil
}

// TileAt returns the terrain code at (x,y), defaulting to dirt.
func (s *Scene) TileAt(x, y int) int {
	if x < 0 || y < 0 || x >= s.Cols || y >= s.Rows || len(s.Terrain) != s.Cols*s.Rows {
		return TerrainDirt
	}
	return s.Terrain[y*s.Cols+x]
}

// BlockedAt reports whether the strategic cell (x,y) is blocked (water/object)
// or out of range.
func (s *Scene) BlockedAt(x, y int) bool {
	if x < 0 || y < 0 || x >= s.Cols || y >= s.Rows {
		return true
	}
	if s.TileAt(x, y) == TerrainWater {
		return true
	}
	if len(s.Blocked) == s.Cols*s.Rows {
		return s.Blocked[y*s.Cols+x] != 0
	}
	return false
}

// Footprint returns the occupied cells of a stack: 1 cell when small, 2 cells
// (x, x+1) when big.
func (s *Stack) Footprint() [][2]int {
	if s.Big {
		return [][2]int{{s.X, s.Y}, {s.X + 1, s.Y}}
	}
	return [][2]int{{s.X, s.Y}}
}

// Cells returns the total occupied strategic cells: hero (1) + stacks (1 or 2
// each). The ruling caps this at 15 (hero + 7 big stacks).
func (s *Scene) Cells() int {
	n := 1
	for i := range s.Stacks {
		if s.Stacks[i].Big {
			n += 2
		} else {
			n++
		}
	}
	return n
}

// Validate enforces the formation ruling: hero occupies 1 cell + at most 7
// stacks, every stack sits on a free strategic cell inside the region, big
// units fit in two adjacent cells, and hero+stacks never overlap.
func (s *Scene) Validate() error {
	if s.Cols < 1 || s.Rows < 1 {
		return fmt.Errorf("scene: bad region %dx%d", s.Cols, s.Rows)
	}
	if s.Tile < 1 {
		s.Tile = 32
	}
	if s.ViewCols <= 0 {
		s.ViewCols = s.Cols
	}
	if s.ViewRows <= 0 {
		s.ViewRows = s.Rows
	}
	if s.ViewCols > s.Cols || s.ViewRows > s.Rows {
		return fmt.Errorf("scene: viewport %dx%d exceeds region %dx%d", s.ViewCols, s.ViewRows, s.Cols, s.Rows)
	}
	if s.Cols*s.Rows != len(s.Terrain) {
		return fmt.Errorf("scene: terrain length %d != cols*rows %d", len(s.Terrain), s.Cols*s.Rows)
	}
	if len(s.Stacks) > 7 {
		return fmt.Errorf("scene: %d stacks exceeds the 7-army limit", len(s.Stacks))
	}
	occ := map[[2]int]string{}
	hero := &s.Hero
	if hero.Def == "" {
		hero.Def = s.HeroDef
	}
	if s.BlockedAt(hero.X, hero.Y) {
		return fmt.Errorf("scene: hero cell (%d,%d) is blocked", hero.X, hero.Y)
	}
	occ[[2]int{hero.X, hero.Y}] = "hero"
	for i := range s.Stacks {
		st := &s.Stacks[i]
		for _, c := range st.Footprint() {
			if s.BlockedAt(c[0], c[1]) {
				return fmt.Errorf("scene: stack %d (%s) cell (%d,%d) is blocked", i, st.Name, c[0], c[1])
			}
			if who, dup := occ[c]; dup {
				return fmt.Errorf("scene: stack %d (%s) overlaps %s at (%d,%d)", i, st.Name, who, c[0], c[1])
			}
			occ[c] = fmt.Sprintf("stack %d (%s)", i, st.Name)
		}
	}
	if s.Cells() > 15 {
		return fmt.Errorf("scene: %d strategic cells exceeds the 15-cell (hero + 7 big) limit", s.Cells())
	}
	if err := s.ValidateBigAgainstCreatures(); err != nil {
		return err
	}
	return nil
}

// ValidateBigAgainstCreatures enforces that every stack that names a creature
// carries the SAME big flag as the VCMI doubleWide truth source: the embedded
// creature table internal/qb/creatures.json (field double_wide, keyed by
// creature key/name). Stacks with an empty Creature are skipped. This is the
// C4 guard: a scene that says Crusaders are big while the truth says
// double_wide=false is refused before any rendering happens.
func (s *Scene) ValidateBigAgainstCreatures() error {
	tbl, err := qb.LoadTable()
	if err != nil {
		return fmt.Errorf("scene: truth table: %w", err)
	}
	return s.ValidateBigAgainstTable(tbl)
}

// ValidateBigAgainstTable is the same check with an explicit creature table
// (tests inject a table instead of the embedded one).
func (s *Scene) ValidateBigAgainstTable(tbl *qb.Table) error {
	if tbl == nil {
		return fmt.Errorf("scene: truth table is nil")
	}
	for i := range s.Stacks {
		st := &s.Stacks[i]
		if st.Creature == "" {
			continue
		}
		c, err := tbl.ByNameOrID(st.Creature)
		if err != nil {
			return fmt.Errorf("scene: stack %d (%s): %w", i, st.Name, err)
		}
		if st.Big != c.DoubleWide {
			return fmt.Errorf("scene: stack %d (%s): big=%v but truth double_wide(%s)=%v",
				i, st.Name, st.Big, c.Key, c.DoubleWide)
		}
	}
	return nil
}
