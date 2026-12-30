package qb

import (
	"encoding/json"
	"io"
	"math"
	"sync"
)

// Event types (same enum as gohe log + "cast").
const (
	TypeBattleStart = "battle_start"
	TypeRoundStart  = "round_start"
	TypeTurn        = "turn"
	TypeMove        = "move"
	TypeWait        = "wait"
	TypeDefend      = "defend"
	TypeMelee       = "melee"
	TypeShot        = "shot"
	TypeRetaliation = "retaliation"
	TypeCast        = "cast"
	TypeRoundEnd    = "round_end"
	TypeResult      = "result"
	TypeSnapshot    = "snapshot"
)

// Factors is the per-factor damage breakdown for one strike.
type Factors struct {
	AttackTotal  float64  `json:"attack_total"`
	DefenseTotal float64  `json:"defense_total"`
	BaseMin      int      `json:"base_min"`
	BaseMax      int      `json:"base_max"`
	Attack       []Factor `json:"attack"`
	Defense      []Factor `json:"defense"`
}

// Factor is one named factor and its value.
type Factor struct {
	Name  string  `json:"name"`
	Value float64 `json:"value"`
}

// StackSnapshot is one alive stack in a per-round snapshot.
type StackSnapshot struct {
	Side    string `json:"side"`
	Slot    int    `json:"slot"`
	Name    string `json:"name"`
	Qty     int    `json:"qty"`
	HP      int    `json:"hp"`
	MaxHP   int    `json:"max_hp"`
	Pos     int    `json:"pos"`
	FirstHP int    `json:"first_hp"`
}

// StackSummary is the end-of-battle per-stack state.
type StackSummary struct {
	ID   int    `json:"id"`
	Name string `json:"name"`
	Qty  int    `json:"qty"`
	HP   int    `json:"hp"`
	Pos  int    `json:"pos"`
}

// Event is one JSONL record (shape compatible with gohe's log.Event).
type Event struct {
	Seq   int    `json:"seq"`
	Round int    `json:"round"`
	Type  string `json:"type"`

	Attacker     string `json:"attacker,omitempty"`
	AttackerSide *int   `json:"attacker_side,omitempty"`
	Defender     string `json:"defender,omitempty"`
	DefenderSide *int   `json:"defender_side,omitempty"`
	Strike       int    `json:"strike,omitempty"`

	DamageMin      *int `json:"damage_min,omitempty"`
	DamageMax      *int `json:"damage_max,omitempty"`
	Damage         *int `json:"damage,omitempty"`
	DefenderLeft   *int `json:"defender_left,omitempty"`
	DefenderHPLeft *int `json:"defender_hp_left,omitempty"`
	Killed         *int `json:"killed,omitempty"`

	Factors *Factors `json:"factors,omitempty"`

	Unit     string `json:"unit,omitempty"`
	Side     *int   `json:"side,omitempty"`
	Slot     *int   `json:"slot,omitempty"`
	Action   string `json:"action,omitempty"`
	From     *int   `json:"from,omitempty"`
	To       *int   `json:"to,omitempty"`
	Distance *int   `json:"distance,omitempty"`
	Target   string `json:"target,omitempty"`

	// cast fields (VC extension, VC spec §4.7)
	Spell        string `json:"spell,omitempty"`
	Mastery      string `json:"mastery,omitempty"`
	ManaCost     *int   `json:"mana_cost,omitempty"`
	ManaLeft     *int   `json:"mana_left,omitempty"`
	TargetStack  string `json:"target_stack,omitempty"`
	TargetHex    *int   `json:"target_hex,omitempty"`
	EffectsBuilt string `json:"effects_applied,omitempty"`

	Phase    string          `json:"phase,omitempty"`
	SnapA    *int            `json:"snap_alive_a,omitempty"`
	SnapB    *int            `json:"snap_alive_b,omitempty"`
	TotalHPA *int            `json:"total_hp_a,omitempty"`
	TotalHPB *int            `json:"total_hp_b,omitempty"`
	Stacks   []StackSnapshot `json:"stacks,omitempty"`

	Winner  string         `json:"winner,omitempty"`
	Rounds  *int           `json:"rounds,omitempty"`
	AliveA  *int           `json:"aliveA,omitempty"`
	AliveB  *int           `json:"aliveB,omitempty"`
	StacksA []StackSummary `json:"stacksA,omitempty"`
	StacksB []StackSummary `json:"stacksB,omitempty"`
}

// Writer appends events as JSON lines.
type Writer struct {
	mu  sync.Mutex
	w   io.Writer
	seq int
	enc *json.Encoder
	err error
}

// NewWriter wraps w; nil w discards.
func NewWriter(w io.Writer) *Writer {
	var enc *json.Encoder
	if w != nil {
		enc = json.NewEncoder(w)
		enc.SetEscapeHTML(false)
	}
	return &Writer{w: w, enc: enc}
}

// Emit assigns seq and writes one line.
func (w *Writer) Emit(ev Event) {
	if w == nil || w.w == nil {
		return
	}
	w.mu.Lock()
	defer w.mu.Unlock()
	ev.Seq = w.seq
	w.seq++
	if err := w.enc.Encode(ev); err != nil && w.err == nil {
		w.err = err
	}
}

// Err returns the first write error.
func (w *Writer) Err() error {
	if w == nil {
		return nil
	}
	w.mu.Lock()
	defer w.mu.Unlock()
	return w.err
}

func sidePtr(s Side) *int { v := int(s); return &v }
func intPtr(v int) *int   { return &v }

func round6(v float64) float64 { return math.Round(v*1e6) / 1e6 }
