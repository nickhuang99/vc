package qb

import (
	"encoding/json"
	"errors"
	"fmt"
	"strconv"
	"strings"
)

// Spec is the raw scenario JSON document (VC spec §2, gohe-compatible).
type Spec struct {
	SideA       []json.RawMessage `json:"sideA"`
	SideB       []json.RawMessage `json:"sideB"`
	SideA2      []json.RawMessage `json:"side_a"`
	SideB2      []json.RawMessage `json:"side_b"`
	HeroA       *Hero             `json:"heroA"`
	HeroB       *Hero             `json:"heroB"`
	HeroA2      *Hero             `json:"hero_a"`
	HeroB2      *Hero             `json:"hero_b"`
	SpellsA     map[string]string `json:"spellsA"`
	SpellsB     map[string]string `json:"spellsB"`
	SpellsA2    map[string]string `json:"spells_a"`
	SpellsB2    map[string]string `json:"spells_b"`
	FormationA  string            `json:"formationA"`
	FormationB  string            `json:"formationB"`
	FormationA2 string            `json:"formation_a"`
	FormationB2 string            `json:"formation_b"`
	MaxRounds   int               `json:"max_rounds"`
	Width       int               `json:"width,omitempty"`
	Height      int               `json:"height,omitempty"`
	Width2      int               `json:"battlefield_width,omitempty"`
	Height2     int               `json:"battlefield_height,omitempty"`
	Trace       bool              `json:"trace"`
	CellWidth   int               `json:"cell_width,omitempty"`
	Seed        int64             `json:"seed"`
	// CastRules: scripted hero casts (VC extension, VC spec §4.7).
	CastRules     []CastRule `json:"cast_rules,omitempty"`
	CastsPerRound int        `json:"casts_per_round"`
	// Display options (not part of the battle contract).
	NoEdgeFix bool `json:"no_edge_fix,omitempty"`
}

// ParseSpec decodes scenario JSON bytes and refuses unknown fields (fail loud).
func ParseSpec(data []byte) (*Spec, error) {
	dec := json.NewDecoder(strings.NewReader(string(data)))
	dec.DisallowUnknownFields()
	var s Spec
	if err := dec.Decode(&s); err != nil {
		return nil, fmt.Errorf("scenario JSON: %w", err)
	}
	if dec.More() {
		return nil, errors.New("scenario JSON: trailing data after the document")
	}
	return &s, nil
}

// Options converts a Spec into battle Options.
func (s *Spec) Options() (Options, error) {
	pick := func(a, b []json.RawMessage) []json.RawMessage {
		if len(a) > 0 {
			return a
		}
		return b
	}
	sa, err := parseSide(pick(s.SideA, s.SideA2))
	if err != nil {
		return Options{}, fmt.Errorf("sideA: %w", err)
	}
	sb, err := parseSide(pick(s.SideB, s.SideB2))
	if err != nil {
		return Options{}, fmt.Errorf("sideB: %w", err)
	}
	if len(sa) == 0 || len(sb) == 0 {
		return Options{}, errors.New("input JSON must contain non-empty sideA and sideB")
	}
	if len(sa) > 7 || len(sb) > 7 {
		return Options{}, errors.New("each side holds at most 7 stacks")
	}
	w, h := s.Width, s.Height
	if w == 0 {
		w = s.Width2
	}
	if h == 0 {
		h = s.Height2
	}
	field, ferr := NewField(Geometry{Width: w, Height: h})
	if ferr != nil {
		return Options{}, fmt.Errorf("battlefield: %w", ferr)
	}
	formA := s.FormationA
	if formA == "" {
		formA = s.FormationA2
	}
	if formA == "" {
		formA = FormationLoose
	}
	formB := s.FormationB
	if formB == "" {
		formB = s.FormationB2
	}
	if formB == "" {
		formB = FormationLoose
	}
	if formA != FormationLoose && formA != FormationTight {
		return Options{}, fmt.Errorf("formationA %q must be loose or tight", formA)
	}
	if formB != FormationLoose && formB != FormationTight {
		return Options{}, fmt.Errorf("formationB %q must be loose or tight", formB)
	}
	heroA, heroB := s.HeroA, s.HeroB
	if heroA == nil {
		heroA = s.HeroA2
	}
	if heroB == nil {
		heroB = s.HeroB2
	}
	if err := ValidateHero(heroA); err != nil {
		return Options{}, fmt.Errorf("heroA: %w", err)
	}
	if err := ValidateHero(heroB); err != nil {
		return Options{}, fmt.Errorf("heroB: %w", err)
	}
	for side, sp := range map[string]map[string]string{"spellsA": firstSpells(s.SpellsA, s.SpellsA2), "spellsB": firstSpells(s.SpellsB, s.SpellsB2)} {
		for name, lvl := range sp {
			vals, ok := SpellBonus[name]
			if !ok {
				return Options{}, fmt.Errorf("%s: unknown spell %q", side, name)
			}
			if _, ok := vals[lvl]; !ok {
				return Options{}, fmt.Errorf("%s: spell %q has unknown mastery %q", side, name, lvl)
			}
		}
	}
	maxRounds := s.MaxRounds
	if maxRounds == 0 {
		maxRounds = 100
	}
	if s.Seed < 0 {
		return Options{}, errors.New("seed must be >= 0")
	}
	o := Options{
		SideA: sa, SideB: sb,
		HeroA: heroA, HeroB: heroB,
		SpellsA:    firstSpells(s.SpellsA, s.SpellsA2),
		SpellsB:    firstSpells(s.SpellsB, s.SpellsB2),
		FormationA: formA, FormationB: formB,
		MaxRounds:     maxRounds,
		Field:         field,
		Trace:         s.Trace,
		Seed:          uint64(s.Seed),
		EdgeFix:       !s.NoEdgeFix,
		CastRules:     s.CastRules,
		CastsPerRound: s.CastsPerRound,
	}
	return o, nil
}

func firstSpells(a, b map[string]string) map[string]string {
	if a != nil {
		return a
	}
	return b
}

func parseSide(raw []json.RawMessage) ([]SideSlot, error) {
	var out []SideSlot
	for i, r := range raw {
		var pair []json.RawMessage
		if err := json.Unmarshal(r, &pair); err != nil || len(pair) != 2 {
			return nil, fmt.Errorf("entry %d: expected [creature, quantity]", i)
		}
		var cre string
		if err := json.Unmarshal(pair[0], &cre); err != nil {
			var num float64
			if err2 := json.Unmarshal(pair[0], &num); err2 != nil {
				return nil, fmt.Errorf("entry %d: creature must be an id or a name", i)
			}
			cre = strconv.Itoa(int(num))
		}
		var qty int
		if err := json.Unmarshal(pair[1], &qty); err != nil {
			var num float64
			if err2 := json.Unmarshal(pair[1], &num); err2 != nil {
				return nil, fmt.Errorf("entry %d: quantity must be an integer", i)
			}
			qty = int(num)
		}
		if qty <= 0 {
			return nil, fmt.Errorf("entry %d: quantity must be > 0", i)
		}
		out = append(out, SideSlot{Creature: strings.TrimSpace(cre), Qty: qty})
	}
	return out, nil
}

// Output is the battle result document.
type Output struct {
	Winner  string         `json:"winner"`
	Reason  string         `json:"reason,omitempty"`
	Rounds  int            `json:"rounds"`
	AliveA  int            `json:"aliveA"`
	AliveB  int            `json:"aliveB"`
	StacksA []StackSummary `json:"stacksA"`
	StacksB []StackSummary `json:"stacksB"`
}

// Run executes a scenario document; lw receives the JSONL events (may be nil).
func Run(data []byte, lw *Writer) (*Output, *Battle, error) {
	spec, err := ParseSpec(data)
	if err != nil {
		return nil, nil, err
	}
	opts, err := spec.Options()
	if err != nil {
		return nil, nil, err
	}
	b, err := New(opts, lw)
	if err != nil {
		return nil, nil, err
	}
	res := b.Run()
	if lw != nil && lw.Err() != nil {
		return nil, b, fmt.Errorf("writing event log: %w", lw.Err())
	}
	return &Output{Winner: res.Winner, Reason: res.Reason, Rounds: res.Rounds, AliveA: res.AliveA, AliveB: res.AliveB,
		StacksA: res.StacksA, StacksB: res.StacksB}, b, nil
}
