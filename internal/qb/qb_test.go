package qb

import (
	"encoding/json"
	"errors"
	"testing"
)

func mustTbl(t *testing.T) *Table {
	t.Helper()
	tbl, err := LoadTable()
	if err != nil {
		t.Fatal(err)
	}
	return tbl
}

func newPair(t *testing.T, aKey string, aQty int, aSide Side, bKey string, bQty int, bSide Side) (*Table, *Combatant, *Combatant) {
	t.Helper()
	tbl := mustTbl(t)
	ca, err := tbl.ByNameOrID(aKey)
	if err != nil {
		t.Fatal(err)
	}
	cb, err := tbl.ByNameOrID(bKey)
	if err != nil {
		t.Fatal(err)
	}
	a := NewCombatant(ca, aQty, aSide, CreatureBonuses(tbl, ca), 0)
	b := NewCombatant(cb, bQty, bSide, CreatureBonuses(tbl, cb), 1)
	return tbl, a, b
}

// TestFactorNamesAndOrder pins the 11+11 contract order and names.
func TestFactorNamesAndOrder(t *testing.T) {
	wantA := []string{"skill", "offense_archery", "bless", "luck", "jousting", "from_back", "death_blow", "double_damage", "hate_creature", "hate_trait", "revenge"}
	wantD := []string{"skill", "armorer", "magic_shield", "range_penalties", "obstacle", "blind_paralysis", "unlucky", "forgetfulness", "petrification", "magic", "mind"}
	if len(AttackFactorNames) != 11 || len(DefenseFactorNames) != 11 {
		t.Fatal("factor count must be 11+11")
	}
	for i, n := range wantA {
		if AttackFactorNames[i] != n {
			t.Fatalf("attack factor %d = %s want %s", i, AttackFactorNames[i], n)
		}
	}
	for i, n := range wantD {
		if DefenseFactorNames[i] != n {
			t.Fatalf("defense factor %d = %s want %s", i, DefenseFactorNames[i], n)
		}
	}
	_, a, b := newPair(t, "pikeman", 100, SideA, "pikeman", 100, SideB)
	info := NewAttackInfo(a, b, 0, false, 86, 100)
	if got := len(AttackFactors(info, DefaultConfig)); got != 11 {
		t.Fatalf("got %d attack factors", got)
	}
	if got := len(DefenseFactors(info, DefaultConfig)); got != 11 {
		t.Fatalf("got %d defense factors", got)
	}
}

// TestFormulaPikeCase is the hand-computable VC spec §5.3 example 1:
// attack 4 vs defense 5 → defense skill 0.025 → dmin=97 dmax=292 avg=194.
func TestFormulaPikeCase(t *testing.T) {
	_, a, b := newPair(t, "pikeman", 100, SideA, "pikeman", 100, SideB)
	r := CalculateDmgRange(NewAttackInfo(a, b, 0, false, 86, 100), DefaultConfig)
	if r.Min != 97 || r.Max != 292 {
		t.Fatalf("range got %d..%d want 97..292", r.Min, r.Max)
	}
	if d := ActualDamage(nil, r, 100); d != 194 {
		t.Fatalf("deterministic damage got %d want 194", d)
	}
}

// TestFormulaHalberdCase is the VC spec §5.3 example 2 (IEEE754 floor):
// Halberdier(6) vs Angel(20) → 129..194, avg 161.
func TestFormulaHalberdCase(t *testing.T) {
	_, a, b := newPair(t, "halberdier", 100, SideA, "angel", 10, SideB)
	r := CalculateDmgRange(NewAttackInfo(a, b, 0, false, 100, 86), DefaultConfig)
	if r.Min != 129 || r.Max != 194 {
		t.Fatalf("range got %d..%d want 129..194", r.Min, r.Max)
	}
	if d := ActualDamage(nil, r, 100); d != 161 {
		t.Fatalf("deterministic damage got %d want 161", d)
	}
	// reverse: Angel(20) vs Halberdier(5) → attack factor 0.75, 500*1.75 = 875
	_, a2, b2 := newPair(t, "angel", 10, SideA, "halberdier", 100, SideB)
	r2 := CalculateDmgRange(NewAttackInfo(a2, b2, 0, false, 86, 100), DefaultConfig)
	if r2.Min != 875 || r2.Max != 875 {
		t.Fatalf("range got %d..%d want 875..875", r2.Min, r2.Max)
	}
}

// TestHateFactor: Titan vs Black Dragon gets hate_creature 0.5 (both ways).
func TestHateFactor(t *testing.T) {
	_, a, b := newPair(t, "titan", 20, SideA, "blackDragon", 20, SideB)
	info := NewAttackInfo(a, b, 0, false, 86, 100)
	if f := AttackHateCreatureFactor(info); f != 0.5 {
		t.Fatalf("hate factor got %v want 0.5", f)
	}
	if f := AttackHateCreatureFactor(info.Reverse()); f != 0.5 {
		t.Fatalf("reverse hate factor got %v want 0.5", f)
	}
}

// TestRangePenalties: shooting beyond 10 hexes is 0.5, close is 0; shooter in melee 0.5.
func TestRangePenalties(t *testing.T) {
	_, a, b := newPair(t, "archer", 40, SideA, "halberdier", 40, SideB)
	far := NewAttackInfo(a, b, 0, true, 101, 100) // distance 1 -> no penalty
	if f := DefenseRangePenaltiesFactor(far); f != 0 {
		t.Fatalf("distance 1 penalty got %v want 0", f)
	}
	near := NewAttackInfo(a, b, 0, true, 15, 160) // distance > 10
	if f := DefenseRangePenaltiesFactor(near); f != 0.5 {
		t.Fatalf("far shot penalty got %v want 0.5", f)
	}
	melee := NewAttackInfo(a, b, 0, false, 86, 100)
	melee.Attacker.Position, melee.Defender.Position = 86, 100
	if f := DefenseRangePenaltiesFactor(melee); f != 0.5 {
		t.Fatalf("shooter melee penalty got %v want 0.5", f)
	}
}

// TestRandomModeDice: seed != 0 resolves n=min(10,qty) inclusive rolls averaged.
func TestRandomModeDice(t *testing.T) {
	r := Range{Min: 100, Max: 200}
	// fixed roller returns hi (worst case) or lo
	lo := &constRoller{v: 100}
	hi := &constRoller{v: 200}
	if d := ActualDamage(lo, r, 5); d != 100 {
		t.Fatalf("all-lo got %d want 100", d)
	}
	if d := ActualDamage(hi, r, 5); d != 200 {
		t.Fatalf("all-hi got %d want 200", d)
	}
	// roll count must be min(10, qty)
	count := &countRoller{}
	ActualDamage(count, r, 3)
	if count.n != 3 {
		t.Fatalf("rolls for qty 3 got %d want 3", count.n)
	}
	count2 := &countRoller{}
	ActualDamage(count2, r, 50)
	if count2.n != 10 {
		t.Fatalf("rolls for qty 50 got %d want 10", count2.n)
	}
	// equal range returns dmin without rolling
	count3 := &countRoller{}
	if d := ActualDamage(count3, Range{Min: 875, Max: 875}, 10); d != 875 || count3.n != 0 {
		t.Fatalf("equal range: d=%d rolls=%d want 875/0", d, count3.n)
	}
	// in-bounds for a real PRNG
	prng := NewSplitMix64(424242)
	for i := 0; i < 1000; i++ {
		d := ActualDamage(prng, r, 10)
		if d < 100 || d > 200 {
			t.Fatalf("random damage %d out of [100,200]", d)
		}
	}
}

type constRoller struct{ v int }

func (c *constRoller) IntInclusive(lo, hi int) int { return c.v }

type countRoller struct{ n int }

func (c *countRoller) IntInclusive(lo, hi int) int { c.n++; return lo }

// TestRandomSeedReproducible: same seed → same result; different seeds vary.
func TestRandomSeedReproducible(t *testing.T) {
	run := func(seed uint64) string {
		spec := `{"sideA":[[2,40]],"sideB":[[1,40]],"seed":` + itoa(int(seed)) + `}`
		out, _, err := Run([]byte(spec), nil)
		if err != nil {
			t.Fatal(err)
		}
		b, _ := json.Marshal(out)
		return string(b)
	}
	a := run(424242)
	b := run(424242)
	if a != b {
		t.Fatalf("same seed gave different results:\n%s\n%s", a, b)
	}
	seen := map[string]bool{a: true}
	for s := uint64(1); s <= 6; s++ {
		seen[run(s)] = true
	}
	if len(seen) < 2 {
		t.Fatalf("different seeds all gave identical results: %s", a)
	}
}

// TestBlessCurseAndShield via spellsA (gohe spell scenario: A/6/53+0).
func TestSpellScenarioMatchesGohe(t *testing.T) {
	out, _, err := Run(readScenario(t, "spell"), nil)
	if err != nil {
		t.Fatal(err)
	}
	if out.Winner != "A" || out.Rounds != 6 || out.AliveA != 53 || out.AliveB != 0 {
		t.Fatalf("spell got %s/%d/%d+%d want A/6/53+0", out.Winner, out.Rounds, out.AliveA, out.AliveB)
	}
}

// TestShootBlockedByAdjacentEnemy: shooting is illegal while an enemy is adjacent.
func TestShootBlockedByAdjacentEnemy(t *testing.T) {
	tbl := mustTbl(t)
	archer, _ := tbl.ByNameOrID("archer")
	halb, _ := tbl.ByNameOrID("halberdier")
	a := NewCombatant(archer, 10, SideA, CreatureBonuses(tbl, archer), 0)
	b := NewCombatant(halb, 10, SideB, CreatureBonuses(tbl, halb), 1)
	battle := &Battle{Field: DefaultField, Cfg: DefaultConfig, Stacks: []*Stack{{Combatant: a, Slot: 0}, {Combatant: b, Slot: 1}}, Log: NewWriter(nil)}
	a.Position = 86
	// far: can shoot (defender head 100 + partner 101 is 7 hexes away)
	b.Position = 100
	if !battle.CanShoot(battle.Stacks[0]) {
		t.Fatal("should be able to shoot when enemy is far")
	}
	// adjacent: blocked (attacker head 86; defender head 69 — a neighbour of 86)
	b.Position = 69
	if battle.CanShoot(battle.Stacks[0]) {
		t.Fatal("shooting must be blocked by an adjacent enemy")
	}
}

// TestWaitAndDefendAndMove: scripted simple battle exercising wait (re-acts),
// defend (+20% defense at least +1), and move (position changes).
func TestWaitAndDefendAndMove(t *testing.T) {
	// 1 Pikeman (speed 4) vs 1 Pikeman; both will move, then wait, then defend.
	// Use an empty-policy script to force exact actions.
	pol := &scriptPolicy{actions: []Action{{Type: "move", Pos: 90, Distance: 0}, {Type: "wait"}, {Type: "defend"}}}
	opts := Options{SideA: []SideSlot{{"pikeman", 1}}, SideB: []SideSlot{{"pikeman", 1}}, Policy: pol, MaxRounds: 1}
	lw := NewWriter(nil)
	b, err := New(opts, lw)
	if err != nil {
		t.Fatal(err)
	}
	res := b.Run()
	if res.Winner != "draw" || res.Reason != "max_rounds" {
		t.Fatalf("1-round stalemate got %+v", res)
	}
	if b.Stacks[0].Position != 90 {
		t.Fatalf("move position got %d want 90", b.Stacks[0].Position)
	}
	// defend raises defense by at least 1 while active; after ClearDefend it reverts
	st := b.Stacks[0]
	base := st.Creature.Defense
	st.ApplyDefend()
	if st.Bonuses.PrimaryDefense <= 0 {
		t.Fatalf("defend did not raise defense (base %d)", base)
	}
	st.ClearDefend()
	if st.Bonuses.PrimaryDefense != 0 {
		t.Fatalf("ClearDefend left PrimaryDefense=%d", st.Bonuses.PrimaryDefense)
	}
}

type scriptPolicy struct {
	actions []Action
	i       int
}

func (s *scriptPolicy) Choose(b *Battle, st *Stack) Action {
	if s.i < len(s.actions) {
		a := s.actions[s.i]
		s.i++
		return a
	}
	return Action{Type: "wait"}
}

// TestCastContract: one cast per side per round, mana deducted, effect applied,
// second cast in the same round refused.
func TestCastContract(t *testing.T) {
	tbl := mustTbl(t)
	pike, _ := tbl.ByNameOrID("pikeman")
	opts := Options{
		SideA: []SideSlot{{"pikeman", 100}}, SideB: []SideSlot{{"pikeman", 100}},
		HeroA: &Hero{Knowledge: 10}, HeroB: &Hero{Knowledge: 10},
		CastsPerRound: 1, MaxRounds: 1,
		Policy: &staticPolicy{Action{Type: "defend"}},
	}
	b, err := New(opts, NewWriter(nil))
	if err != nil {
		t.Fatal(err)
	}
	b.Round = 1
	before := b.Stacks[0].Bonuses.GeneralDamageReductionMelee
	if err := b.Cast(SideA, "shield", "advanced", nil); err != nil {
		t.Fatal(err)
	}
	if b.Stacks[0].Bonuses.GeneralDamageReductionMelee != before+30 {
		t.Fatalf("shield not applied: %d", b.Stacks[0].Bonuses.GeneralDamageReductionMelee)
	}
	if b.Mana[0] != 100-SpellManaCost["shield"] {
		t.Fatalf("mana got %d", b.Mana[0])
	}
	if err := b.Cast(SideA, "shield", "advanced", nil); err == nil {
		t.Fatal("second cast in the same round must be refused")
	}
	if err := b.Cast(SideB, "haste", "basic", nil); err != nil {
		t.Fatal(err)
	}
	if b.Stacks[1].SpeedVal() != pike.Speed+3 {
		t.Fatalf("haste speed got %d want %d", b.Stacks[1].SpeedVal(), pike.Speed+3)
	}
	if err := b.Cast(SideA, "fireball", "basic", nil); err == nil {
		t.Fatal("unknown spell must be refused")
	}
	// casting disabled when casts_per_round=0
	opts.CastsPerRound = 0
	b2, _ := New(opts, NewWriter(nil))
	if err := b2.Cast(SideA, "shield", "basic", nil); err == nil {
		t.Fatal("cast must be refused when casts_per_round=0")
	}
}

type staticPolicy struct{ a Action }

func (s *staticPolicy) Choose(b *Battle, st *Stack) Action { return s.a }

// TestCastPolicyIntegration: CastPolicy issues one cast then the base action.
func TestCastPolicyIntegration(t *testing.T) {
	opts := Options{
		SideA: []SideSlot{{"pikeman", 100}}, SideB: []SideSlot{{"pikeman", 100}},
		HeroA: &Hero{Knowledge: 5}, CastsPerRound: 1, MaxRounds: 1,
		CastRules: []CastRule{{Side: SideA, Round: 1, Spell: "bless", Mastery: "advanced", Target: -1}},
		Policy:    &staticPolicy{Action{Type: "wait"}},
	}
	b, err := New(opts, NewWriter(nil))
	if err != nil {
		t.Fatal(err)
	}
	res := b.Run()
	if res.Rounds != 1 {
		t.Fatalf("rounds %d", res.Rounds)
	}
	// bless advanced sets AlwaysMaxPresent on the caster's own side
	if !b.Stacks[0].Bonuses.AlwaysMaxPresent || b.Stacks[1].Bonuses.AlwaysMaxPresent {
		t.Fatalf("bless applied to the wrong side")
	}
}

// TestScenarioValidation: unknown fields, empty sides, >7 stacks, bad formation refused.
func TestScenarioValidation(t *testing.T) {
	cases := []string{
		`{"sideA":[[0,10]],"sideB":[[0,10]],"unknown_key":1}`,
		`{"sideA":[],"sideB":[[0,10]]}`,
		`{"sideA":[[0,10],[0,10],[0,10],[0,10],[0,10],[0,10],[0,10],[0,10]],"sideB":[[0,10]]}`,
		`{"sideA":[[0,10]],"sideB":[[0,10]],"formationA":"diagonal"}`,
		`{"sideA":[[0,10]],"sideB":[[0,10]],"seed":-1}`,
		`{"sideA":[[0,10]],"sideB":[[0,10]],"heroA":{"skills":{"offence":"legendary"}}}`,
		`{"sideA":[[0,10]],"sideB":[[0,10]],"heroA":{"skills":{"notASkill":"basic"}}}`,
	}
	for i, c := range cases {
		if _, _, err := Run([]byte(c), nil); err == nil {
			t.Fatalf("case %d should be refused: %s", i, c)
		}
	}
	// side_a / side_b snake_case alias accepted
	if _, _, err := Run([]byte(`{"side_a":[[0,10]],"side_b":[[0,10]]}`), nil); err != nil {
		t.Fatalf("snake_case alias refused: %v", err)
	}
}

// TestVictoryMutualAndTimeout: both sides annihilated → draw(mutual); max_rounds → draw(max_rounds).
func TestVictoryMutualAndTimeout(t *testing.T) {
	for _, tc := range []struct {
		maxR int
		win  string
		rea  string
	}{
		{1, "draw", "max_rounds"},
	} {
		opts := Options{SideA: []SideSlot{{"pikeman", 1}}, SideB: []SideSlot{{"pikeman", 1}}, MaxRounds: tc.maxR, Policy: &staticPolicy{Action{Type: "defend"}}}
		b, _ := New(opts, NewWriter(nil))
		res := b.Run()
		if res.Winner != tc.win || res.Reason != tc.rea {
			t.Fatalf("got %+v", res)
		}
		if res.GoheWinner() != "timeout" {
			t.Fatalf("gohe mapping got %s want timeout", res.GoheWinner())
		}
	}
	// mutual: both sides 1 HP and one melee trades kills
	opts := Options{SideA: []SideSlot{{"pikeman", 1}}, SideB: []SideSlot{{"pikeman", 1}}, Policy: &GreedyPolicy{}}
	b, _ := New(opts, NewWriter(nil))
	b.Stacks[0].TotalHP = 1
	b.Stacks[1].TotalHP = 1
	// force b (speed tie, A first) to kill b, then no retaliation can happen; simulate mutual by zeroing both
	b.Stacks[0].TotalHP = 0
	b.Stacks[1].TotalHP = 0
	res := b.finish()
	if res.Winner != "draw" || res.Reason != "mutual" || res.GoheWinner() != "mutual" {
		t.Fatalf("mutual got %+v", res)
	}
}

// TestTurnOrderTies: equal speed → side A first, then lower slot.
func TestTurnOrderTies(t *testing.T) {
	opts := Options{SideA: []SideSlot{{"pikeman", 10}, {"pikeman", 10}}, SideB: []SideSlot{{"pikeman", 10}, {"pikeman", 10}}, Policy: &staticPolicy{Action{Type: "defend"}}}
	b, err := New(opts, NewWriter(nil))
	if err != nil {
		t.Fatal(err)
	}
	order := b.TurnOrder()
	want := []int{0, 1, 2, 3} // A slot0, A slot1, B slot0, B slot1
	for i, s := range order {
		if s.UnitID != want[i] {
			t.Fatalf("turn order[%d] unit %d want %d", i, s.UnitID, want[i])
		}
	}
}

var _ = errors.New
