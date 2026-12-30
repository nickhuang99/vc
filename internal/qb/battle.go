package qb

import (
	"errors"
	"math"
)

// IneffectiveScore mirrors AttackPossibility: a negative score below which an
// attack is not worth taking.
const IneffectiveScore = -100000000.0

// SideSlot is one (creature, quantity) entry of a side.
type SideSlot struct {
	Creature string
	Qty      int
}

// CastRule is one scripted hero cast (used by CastPolicy tests/CLI demos).
type CastRule struct {
	Side    Side
	Round   int    // round number (1-based) when the cast becomes available
	Spell   string // haste|slow|bless|curse|shield|airShield|slayer
	Mastery string // basic|advanced|expert
	Target  int    // target stack slot on the enemy side; -1 = own side
}

// SpellManaCost is VC's minimal fixed mana-cost table for the 7 cast spells
// (VC spec §4.7: fixed per spell; not a VCMI oracle value).
var SpellManaCost = map[string]int{
	"haste": 3, "slow": 3, "bless": 2, "curse": 2, "shield": 2, "airShield": 2, "slayer": 2,
}

// SpellLevel is the H3 spell level (cost base).
var SpellLevel = map[string]int{"haste": 2, "slow": 2, "bless": 1, "curse": 1, "shield": 1, "airShield": 2, "slayer": 2}

// Options is the scenario input for one battle.
type Options struct {
	SideA      []SideSlot
	SideB      []SideSlot
	HeroA      *Hero
	HeroB      *Hero
	SpellsA    map[string]string
	SpellsB    map[string]string
	FormationA string
	FormationB string
	MaxRounds  int
	Field      *Field
	Obstacles  []Hex
	Trace      bool
	// Seed: 0 = deterministic (average damage, gohe-compatible);
	// non-zero = random mode (per-strike n=min(10,qty) inclusive rolls).
	Seed uint64
	// EdgeFix applies the VCMI getClosestTile correction for a double-wide
	// head whose partner falls on a side column (VC spec §3.1 D2). Default is
	// true (VCMI behaviour); false is the gohe baseline.
	EdgeFix bool
	// Policy is the replaceable AI (nil = GreedyPolicy, the gohe 1-ply greedy).
	Policy Policy
	// CastRules, when non-nil, wrap the policy with scripted hero casts.
	CastRules []CastRule
	// CapsPerRound limits hero casts per side per round (0 = no casts).
	CastsPerRound int
	// StartMana overrides the initial mana (default knowledge*10).
	StartMana [2]int
	// HasStartMana lets StartMana{0,0} be an explicit zero.
	HasStartMana bool
}

// Stack is a battle unit: Combatant + slot + slow percentage + owner hero.
type Stack struct {
	*Combatant
	Slot        int
	SlowPercent int
	Hero        *Hero
}

// SpeedVal is the effective speed with the slow percentage applied.
func (s *Stack) SpeedVal() int {
	v := s.Combatant.Speed()
	if s.Bonuses.SlowPercent != 0 {
		v = int(float64(v) * float64(100-s.Bonuses.SlowPercent) / 100.0)
	}
	if v < 0 {
		v = 0
	}
	return v
}

// ApplyDefend is doDefendAction: +20% defense, at least +1.
func (s *Stack) ApplyDefend() {
	s.Defending = true
	base := s.Creature.Defense + s.Bonuses.PrimaryDefense
	diff := int(float64(base)*1.2) - base
	if diff == 0 {
		diff = 1
	}
	s.Bonuses.PrimaryDefense += diff
}

// ClearDefend reverses ApplyDefend.
func (s *Stack) ClearDefend() {
	if !s.Defending {
		return
	}
	base := s.Creature.Defense + s.Bonuses.PrimaryDefense
	diff := int(float64(base)*1.2) - base
	if diff == 0 {
		diff = 1
	}
	s.Bonuses.PrimaryDefense -= diff
	s.Defending = false
}

// Result is the battle outcome.
type Result struct {
	Winner  string // "A" | "B" | "draw"
	Reason  string // "" | "mutual" | "max_rounds"
	Rounds  int
	AliveA  int
	AliveB  int
	StacksA []StackSummary
	StacksB []StackSummary
}

// GoheWinner maps the VC winner/reason onto gohe's enum for comparison.
func (r Result) GoheWinner() string {
	switch r.Reason {
	case "mutual":
		return "mutual"
	case "max_rounds":
		return "timeout"
	}
	return r.Winner
}

// Battle is the mutable simulation state.
type Battle struct {
	Cfg       Config
	Field     *Field
	Obstacles []Hex
	MaxRounds int
	Stacks    []*Stack
	Round     int
	Log       *Writer
	Trace     bool
	RNG       Roller
	Heroes    [2]*Hero
	Mana      [2]int
	Casts     [2]int // casts this round
	Options   Options

	casting     [2]int // rule cursor
	policy      Policy
	policyState map[string]bool
}

// New constructs a Battle from Options (default field 17x11).
func New(opts Options, lw *Writer) (*Battle, error) {
	tbl, err := LoadTable()
	if err != nil {
		return nil, err
	}
	field := opts.Field
	if field == nil {
		field = DefaultField
	}
	for _, h := range opts.Obstacles {
		if !field.Available(h) {
			return nil, errors.New("invalid obstacle hex")
		}
	}
	b := &Battle{Cfg: DefaultConfig, Field: field, Obstacles: opts.Obstacles, MaxRounds: opts.MaxRounds, Log: lw, Trace: opts.Trace, Options: opts}
	b.Cfg.Field = field
	if b.MaxRounds <= 0 {
		b.MaxRounds = 100
	}
	if opts.Seed != 0 {
		b.RNG = NewSplitMix64(opts.Seed)
	}
	b.Heroes = [2]*Hero{opts.HeroA, opts.HeroB}
	for s := 0; s < 2; s++ {
		if b.Heroes[s] != nil && opts.CastsPerRound > 0 {
			m := opts.StartMana[s]
			if !opts.HasStartMana {
				m = b.Heroes[s].Knowledge * 10
			}
			b.Mana[s] = m
		}
	}
	policy := opts.Policy
	if policy == nil {
		policy = &GreedyPolicy{}
	}
	if len(opts.CastRules) > 0 {
		policy = &CastPolicy{Base: policy, Rules: opts.CastRules}
	}
	b.policy = policy

	uid := 0
	sides := []struct {
		side   Side
		spec   []SideSlot
		hero   *Hero
		spells map[string]string
		form   string
		name   string
	}{
		{SideA, opts.SideA, opts.HeroA, opts.SpellsA, opts.FormationA, "attacker"},
		{SideB, opts.SideB, opts.HeroB, opts.SpellsB, opts.FormationB, "defender"},
	}
	for _, sd := range sides {
		// Resolve creatures first so double_wide flags drive placement.
		crs := make([]*Creature, len(sd.spec))
		dw := make([]bool, len(sd.spec))
		for i, item := range sd.spec {
			cr, err := tbl.ByNameOrID(item.Creature)
			if err != nil {
				return nil, err
			}
			crs[i] = cr
			dw[i] = cr.DoubleWide
		}
		positions, perr := field.PlaceStacks(sd.name, len(sd.spec), sd.form, b.Obstacles, dw, opts.EdgeFix)
		if perr != nil {
			return nil, perr
		}
		for slot, item := range sd.spec {
			cr := crs[slot]
			bonus := CreatureBonuses(tbl, cr)
			ApplyHeroBonuses(bonus, sd.hero)
			ApplySpells(bonus, sd.spells)
			st := &Stack{Combatant: NewCombatant(cr, item.Qty, sd.side, bonus, uid), Slot: slot, Hero: sd.hero}
			st.Combatant.Field = field
			if slot < len(positions) {
				st.Position = positions[slot]
			}
			b.Stacks = append(b.Stacks, st)
			uid++
		}
	}
	return b, nil
}

// Alive returns the living stacks (optionally of one side: side != nil).
func (b *Battle) Alive(side *Side) []*Stack {
	var out []*Stack
	for _, s := range b.Stacks {
		if !s.Alive() || (side != nil && s.Side != *side) {
			continue
		}
		out = append(out, s)
	}
	return out
}

// HexesOccupied lists the hexes of living stacks excluding one.
func (b *Battle) HexesOccupied(exclude *Stack) []Hex {
	var out []Hex
	for _, s := range b.Stacks {
		if !s.Alive() || s == exclude {
			continue
		}
		out = append(out, s.Hexes(s.Position)...)
	}
	return out
}

// Adjacency is battleAdjacentUnits.
func (b *Battle) Adjacency(s *Stack) []*Stack {
	sur := b.Field.SurroundingHexes(s.Position, s.DoubleWide(), s.Side)
	var out []*Stack
	for _, o := range b.Alive(nil) {
		if o == s {
			continue
		}
		for _, h := range o.Hexes(o.Position) {
			if containsHex(sur, h) {
				out = append(out, o)
				break
			}
		}
	}
	return out
}

// CanShoot is battleCanShoot(stack): shots left and not blocked by an enemy.
func (b *Battle) CanShoot(s *Stack) bool {
	if !s.CanShoot() {
		return false
	}
	for _, adj := range b.Adjacency(s) {
		if adj.Side != s.Side {
			return false
		}
	}
	return true
}

// CanShootTarget is battleCanShoot(stack, dest).
func (b *Battle) CanShootTarget(s, target *Stack) bool {
	if !b.CanShoot(s) || !target.Alive() {
		return false
	}
	if s.Bonuses.LimitedShootingRange != nil {
		rng := *s.Bonuses.LimitedShootingRange
		ok := false
		for _, h := range target.Hexes(target.Position) {
			if b.Field.Distance(s.Position, h) <= rng {
				ok = true
				break
			}
		}
		if !ok {
			return false
		}
	}
	return true
}

// ReachableHexes is getReachability + battleGetAvailableHexes.
func (b *Battle) ReachableHexes(s *Stack) ([]int, []Hex) {
	acc := b.Field.BuildAccessibility(b.HexesOccupied(s), b.Obstacles)
	for _, h := range s.Hexes(s.Position) {
		if b.Field.Valid(h) {
			acc[h] = AccAccessible
		}
	}
	dist, _ := b.Field.Reachability(acc, s.Position, s.DoubleWide(), s.Side, s.Creature.Flying, s.Hexes(s.Position))
	return dist, b.Field.AvailableHexes(dist, s.SpeedVal())
}

// MeleeFrom is CStack::isMeleeAttackPossible.
func (b *Battle) MeleeFrom(attacker *Stack, pos Hex, defender *Stack) bool {
	return b.Field.IsMeleeAttackPossible(pos, attacker.DoubleWide(), attacker.Side,
		defender.Position, defender.DoubleWide(), defender.Side)
}

// HPFunction is AttackPossibility's hpFunction.
func HPFunction(start, end, maxHP int) float64 {
	rs := float64(start) / float64(maxHP)
	re := float64(end) / float64(maxHP)
	const base = 0.666666
	return (base * (4 - rs - re)) * (rs - re) / 2.0
}

// CalculateDamageReduce is AttackPossibility::calculateDamageReduce.
func (b *Battle) CalculateDamageReduce(attacker, defender *Stack, damageDealt int) float64 {
	const healthBounty, killBounty = 0.5, 0.5
	maxHP := defender.MaxHealth
	avail := defender.FirstHPLeft() + (defender.Count()-1)*maxHP
	if damageDealt > avail {
		damageDealt = avail
	}
	enemyDmg := AverageDamage(NewAttackInfo(defender.Combatant, attacker.Combatant, 0,
		b.CanShootTarget(defender, attacker), defender.Position, attacker.Position), b.Cfg)
	enemiesKilled := damageDealt / maxHP
	if damageDealt%maxHP >= defender.FirstHPLeft() {
		enemiesKilled++
	}
	cnt := defender.Count()
	if cnt < 1 {
		cnt = 1
	}
	damagePerEnemy := float64(enemyDmg) / float64(cnt)
	exceeding := damageDealt % maxHP
	hpValue := float64(damageDealt / maxHP)
	if defender.FirstHPLeft() >= exceeding {
		hpValue += HPFunction(defender.FirstHPLeft(), defender.FirstHPLeft()-exceeding, maxHP)
	} else {
		hpValue += HPFunction(defender.FirstHPLeft(), 0, maxHP)
		hpValue += HPFunction(maxHP, maxHP+defender.FirstHPLeft()-exceeding, maxHP)
	}
	return damagePerEnemy * (float64(enemiesKilled)*killBounty + hpValue*healthBounty)
}

// factorsOf builds the per-factor breakdown for a strike.
func (b *Battle) factorsOf(info AttackInfo) *Factors {
	baseMin, baseMax := BaseDamageStack(info)
	atk := AttackFactors(info, b.Cfg)
	def := DefenseFactors(info, b.Cfg)
	at := 1.0
	af := make([]Factor, len(atk))
	for i, v := range atk {
		at += v
		af[i] = Factor{Name: AttackFactorNames[i], Value: round6(v)}
	}
	dt := 1.0
	df := make([]Factor, len(def))
	for i, v := range def {
		dt *= 1 - math.Min(1.0, v)
		df[i] = Factor{Name: DefenseFactorNames[i], Value: round6(v)}
	}
	return &Factors{AttackTotal: round6(at), DefenseTotal: round6(dt), BaseMin: baseMin, BaseMax: baseMax, Attack: af, Defense: df}
}

// ResolveAttack applies one attack action (strikes, retaliation, shots).
func (b *Battle) ResolveAttack(attacker, defender *Stack, shooting bool, moveDistance int, fromPos *Hex, roundNo int) {
	if fromPos != nil {
		attacker.Position = *fromPos
	}
	totalAttacks := attacker.TotalAttacks(shooting)
	for i := 0; i < totalAttacks; i++ {
		if !attacker.Alive() || !defender.Alive() {
			break
		}
		charge := 0
		if i == 0 {
			charge = moveDistance
		}
		info := NewAttackInfo(attacker.Combatant, defender.Combatant, charge, shooting, attacker.Position, defender.Position)
		rng := CalculateDmgRange(info, b.Cfg)
		dealt := 0
		if rng.Max > 0 {
			dealt = ActualDamage(b.RNG, rng, attacker.Count())
			if dealt < 1 {
				dealt = 1
			}
		}
		if shooting {
			attacker.Bonuses.ShotsUsed++
		}
		if dealt <= 0 {
			break
		}
		before := defender.Count()
		applied := defender.Damage(dealt)
		typ := TypeMelee
		if shooting {
			typ = TypeShot
		}
		b.Log.Emit(Event{
			Round: roundNo, Type: typ,
			Attacker: attacker.Creature.Name, AttackerSide: sidePtr(attacker.Side),
			Defender: defender.Creature.Name, DefenderSide: sidePtr(defender.Side),
			Strike:    i + 1,
			DamageMin: intPtr(rng.Min), DamageMax: intPtr(rng.Max), Damage: intPtr(applied),
			DefenderLeft: intPtr(defender.Count()), DefenderHPLeft: intPtr(defender.AvailableHealth()),
			Killed:  intPtr(before - defender.Count()),
			Factors: b.factorsOf(info),
		})
		if !shooting && i == 0 && defender.Alive() && defender.AbleToRetaliate() && !attacker.Bonuses.BlocksRetaliation {
			rinfo := NewAttackInfo(defender.Combatant, attacker.Combatant, 0, false, defender.Position, attacker.Position)
			rr := CalculateDmgRange(rinfo, b.Cfg)
			rdealt := 0
			if rr.Max > 0 {
				rdealt = ActualDamage(b.RNG, rr, defender.Count())
				if rdealt < 1 {
					rdealt = 1
				}
			}
			defender.UseRetaliation()
			if rdealt > 0 && attacker.Alive() {
				abefore := attacker.Count()
				rapplied := attacker.Damage(rdealt)
				b.Log.Emit(Event{
					Round: roundNo, Type: TypeRetaliation,
					Attacker: defender.Creature.Name, AttackerSide: sidePtr(defender.Side),
					Defender: attacker.Creature.Name, DefenderSide: sidePtr(attacker.Side),
					DamageMin: intPtr(rr.Min), DamageMax: intPtr(rr.Max), Damage: intPtr(rapplied),
					DefenderLeft: intPtr(attacker.Count()), DefenderHPLeft: intPtr(attacker.AvailableHealth()),
					Killed:  intPtr(abefore - attacker.Count()),
					Factors: b.factorsOf(rinfo),
				})
			}
		}
	}
}

// Cast applies a hero cast action (VC spec §4.7): 1 cast per side per round,
// mana cost from SpellManaCost, effect = the same SpellBonus as start spells.
func (b *Battle) Cast(side Side, spell, mastery string, target *Stack) error {
	h := b.Heroes[side]
	if h == nil {
		return errors.New("cast: side has no hero")
	}
	if b.Options.CastsPerRound <= 0 {
		return errors.New("cast: casting is disabled (casts_per_round=0)")
	}
	if b.Casts[side] >= b.Options.CastsPerRound {
		return errors.New("cast: casts_per_round limit reached")
	}
	vals, ok := SpellBonus[spell]
	if !ok {
		return errors.New("cast: unknown spell " + spell)
	}
	if _, ok := vals[mastery]; !ok || mastery == "" {
		return errors.New("cast: unknown mastery " + mastery)
	}
	if spell != "haste" && spell != "slow" && spell != "bless" && spell != "curse" && spell != "shield" && spell != "airShield" && spell != "slayer" {
		return errors.New("cast: spell not in the 7-spell VC contract")
	}
	cost := SpellManaCost[spell]
	if b.Mana[side] < cost {
		return errors.New("cast: not enough mana")
	}
	var stacks []*Stack
	for _, s := range b.Alive(nil) {
		if target != nil {
			if s == target {
				stacks = append(stacks, s)
			}
			continue
		}
		if s.Side == side {
			stacks = append(stacks, s)
		}
	}
	if len(stacks) == 0 {
		return errors.New("cast: no target")
	}
	b.Mana[side] -= cost
	b.Casts[side]++
	apply := func(st *Stack) {
		switch spell {
		case "haste":
			if st.Bonuses.SlowPercent == 0 {
				st.Bonuses.StacksSpeed += vals[mastery]
			}
		case "slow":
			if st.Bonuses.StacksSpeed == 0 {
				st.Bonuses.SlowPercent = vals[mastery]
			}
		case "bless":
			st.Bonuses.AlwaysMaxDamage += vals[mastery]
			st.Bonuses.AlwaysMaxPresent = true
		case "curse":
			st.Bonuses.AlwaysMinDamage += vals[mastery]
			st.Bonuses.AlwaysMinPresent = true
		case "shield":
			st.Bonuses.GeneralDamageReductionMelee += vals[mastery]
		case "airShield":
			st.Bonuses.GeneralDamageReductionRanged += vals[mastery]
		case "slayer":
			lvl := vals[mastery]
			st.Bonuses.SlayerLevel = &lvl
		}
	}
	for _, st := range stacks {
		apply(st)
	}
	ev := Event{Round: b.Round, Type: TypeCast, Side: sidePtr(side), Spell: spell, Mastery: mastery,
		ManaCost: intPtr(cost), ManaLeft: intPtr(b.Mana[side]), Action: "cast", EffectsBuilt: spell}
	if target != nil {
		ev.TargetStack = target.Creature.Name
		ev.TargetHex = intPtr(int(target.Position))
	}
	b.Log.Emit(ev)
	return nil
}

// TurnOrder is CMP_stack: speed desc, tie → side (A first), then slot.
func (b *Battle) TurnOrder() []*Stack {
	var living []*Stack
	for _, s := range b.Stacks {
		if s.Alive() {
			living = append(living, s)
		}
	}
	for i := 1; i < len(living); i++ {
		for j := i; j > 0; j-- {
			a, c := living[j-1], living[j]
			sa, sc := a.SpeedVal(), c.SpeedVal()
			if sc > sa || (sc == sa && int(c.Side) < int(a.Side)) || (sc == sa && c.Side == a.Side && c.Slot < a.Slot) {
				living[j-1], living[j] = c, a
			} else {
				break
			}
		}
	}
	return living
}

// Act applies one action to the state and emits its log event.
func (b *Battle) Act(stack *Stack, a Action, roundNo int) error {
	switch a.Type {
	case "shoot":
		b.Log.Emit(Event{Round: roundNo, Type: TypeTurn, Unit: stack.Creature.Name, Side: sidePtr(stack.Side), Slot: intPtr(stack.Slot), Action: "shoot", Target: a.Target.Creature.Name})
		b.ResolveAttack(stack, a.Target, true, 0, nil, roundNo)
	case "melee":
		from := a.Pos
		b.Log.Emit(Event{Round: roundNo, Type: TypeTurn, Unit: stack.Creature.Name, Side: sidePtr(stack.Side), Slot: intPtr(stack.Slot), Action: "melee", Target: a.Target.Creature.Name, From: intPtr(int(stack.Position)), To: intPtr(int(a.Pos)), Distance: intPtr(a.MoveDistance)})
		b.ResolveAttack(stack, a.Target, false, a.MoveDistance, &from, roundNo)
	case "move":
		from := stack.Position
		stack.Position = a.Pos
		b.Log.Emit(Event{Round: roundNo, Type: TypeMove, Unit: stack.Creature.Name, Side: sidePtr(stack.Side), Slot: intPtr(stack.Slot), Action: "move", From: intPtr(int(from)), To: intPtr(int(a.Pos)), Distance: intPtr(a.Distance)})
	case "defend":
		stack.ApplyDefend()
		b.Log.Emit(Event{Round: roundNo, Type: TypeDefend, Unit: stack.Creature.Name, Side: sidePtr(stack.Side), Slot: intPtr(stack.Slot), Action: "defend"})
	case "wait":
		b.Log.Emit(Event{Round: roundNo, Type: TypeWait, Unit: stack.Creature.Name, Side: sidePtr(stack.Side), Slot: intPtr(stack.Slot), Action: "wait"})
	case "cast":
		return b.Cast(a.Side, a.Spell, a.Mastery, a.CastTarget)
	case "none":
		return nil
	default:
		return errors.New("unknown action type " + a.Type)
	}
	return nil
}

// StackSummary builds the end-of-battle per-stack summary for one side.
func (b *Battle) StackSummary(side Side) []StackSummary {
	var out []StackSummary
	for _, s := range b.Stacks {
		if s.Side == side {
			out = append(out, StackSummary{ID: s.Creature.ID, Name: s.Creature.Name, Qty: s.Count(), HP: s.AvailableHealth(), Pos: int(s.Position)})
		}
	}
	return out
}

func (b *Battle) aliveCount(side Side) int {
	n := 0
	for _, s := range b.Stacks {
		if s.Side == side && s.Alive() {
			n += s.Count()
		}
	}
	return n
}

// Snapshot emits a per-round snapshot event ("start" or "round").
func (b *Battle) Snapshot(phase string) {
	if b.Log == nil {
		return
	}
	aliveA, aliveB, hpA, hpB := 0, 0, 0, 0
	var stacks []StackSnapshot
	for _, s := range b.Stacks {
		if !s.Alive() {
			continue
		}
		side := "A"
		if s.Side == SideB {
			side = "B"
		}
		stacks = append(stacks, StackSnapshot{Side: side, Slot: s.Slot, Name: s.Creature.Key,
			Qty: s.Count(), HP: s.AvailableHealth(), MaxHP: s.MaxHealth, Pos: int(s.Position), FirstHP: s.FirstHPLeft()})
		if side == "A" {
			aliveA += s.Count()
			hpA += s.AvailableHealth()
		} else {
			aliveB += s.Count()
			hpB += s.AvailableHealth()
		}
	}
	b.Log.Emit(Event{Round: b.Round, Type: TypeSnapshot, Phase: phase,
		SnapA: &aliveA, SnapB: &aliveB, TotalHPA: &hpA, TotalHPB: &hpB, Stacks: stacks})
}

// Run executes the round loop until a side dies or max_rounds is reached.
func (b *Battle) Run() Result {
	att, def := SideA, SideB
	b.Round = 0
	if b.Trace {
		b.Log.Emit(Event{Round: 0, Type: TypeBattleStart})
		b.Snapshot("start")
	}
	for b.Round < b.MaxRounds && len(b.Alive(&att)) > 0 && len(b.Alive(&def)) > 0 {
		b.Round++
		b.Log.Emit(Event{Round: b.Round, Type: TypeRoundStart})
		for _, s := range b.Stacks {
			s.ResetRound()
		}
		b.Casts = [2]int{}
		var waiting []*Stack
		queue := b.TurnOrder()
		acted := map[int]bool{}
		for len(queue) > 0 && len(b.Alive(&att)) > 0 && len(b.Alive(&def)) > 0 {
			stack := queue[0]
			queue = queue[1:]
			if !stack.Alive() || acted[stack.UnitID] {
				continue
			}
			stack.ClearDefend()
			a := b.policy.Choose(b, stack)
			for tries := 0; a.Type == "cast" && tries < 8; tries++ {
				// A cast does not consume the stack's turn: apply and re-choose.
				if err := b.Act(stack, a, b.Round); err != nil {
					return b.finish()
				}
				a = b.policy.Choose(b, stack)
			}
			if a.Type == "wait" && stack.Waited {
				// A policy may not wait twice: degrade to defend (keeps the loop finite).
				a = Action{Type: "defend"}
			}
			if err := b.Act(stack, a, b.Round); err != nil {
				return b.finish()
			}
			if a.Type == "wait" {
				stack.Waited = true
				waiting = append(waiting, stack)
			} else {
				acted[stack.UnitID] = true
			}
			if len(queue) == 0 && len(waiting) > 0 {
				queue = waiting
				waiting = nil
			}
		}
		b.Log.Emit(Event{Round: b.Round, Type: TypeRoundEnd})
		if b.Trace {
			b.Snapshot("round")
		}
	}
	return b.finish()
}

func (b *Battle) finish() Result {
	a, bb := b.aliveCount(SideA), b.aliveCount(SideB)
	res := Result{Rounds: b.Round, AliveA: a, AliveB: bb,
		StacksA: b.StackSummary(SideA), StacksB: b.StackSummary(SideB)}
	switch {
	case a > 0 && bb == 0:
		res.Winner = "A"
	case bb > 0 && a == 0:
		res.Winner = "B"
	case a == 0 && bb == 0:
		res.Winner = "draw"
		res.Reason = "mutual"
	case b.Round >= b.MaxRounds:
		res.Winner = "draw"
		res.Reason = "max_rounds"
	default:
		res.Winner = "draw"
	}
	b.Log.Emit(Event{Round: b.Round, Type: TypeResult, Winner: res.Winner, Rounds: intPtr(b.Round),
		AliveA: intPtr(a), AliveB: intPtr(bb), StacksA: res.StacksA, StacksB: res.StacksB})
	return res
}
