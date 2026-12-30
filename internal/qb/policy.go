package qb

import (
	"math"
	"sort"
)

// Action is one chosen action. Type is one of:
//
//	shoot | melee | move | wait | defend | cast | none
type Action struct {
	Type         string
	Target       *Stack
	Pos          Hex
	MoveDistance int
	Distance     int // move: distance to nearest enemy after the move (bestD)
	// cast fields
	Side       Side
	Spell      string
	Mastery    string
	CastTarget *Stack
}

// Policy is the replaceable AI strategy: Choose returns the next action for
// stack in state b. The default is GreedyPolicy (the gohe 1-ply greedy: shoot
// / melee / move toward nearest enemy / wait / defend).
type Policy interface {
	Choose(b *Battle, stack *Stack) Action
}

// GreedyPolicy is a 1-ply greedy strategy (BattleEvaluator-style).
type GreedyPolicy struct{}

// Choose implements Policy.
func (g *GreedyPolicy) Choose(b *Battle, stack *Stack) Action {
	var enemies []*Stack
	for _, s := range b.Alive(nil) {
		if s.Side != stack.Side {
			enemies = append(enemies, s)
		}
	}
	if len(enemies) == 0 {
		return Action{Type: "none"}
	}
	hasBest := false
	bestVal := 0.0
	var best Action

	if b.CanShoot(stack) {
		for _, tgt := range enemies {
			if !b.CanShootTarget(stack, tgt) {
				continue
			}
			val, _ := b.evaluateAttack(stack, tgt, true, Invalid, 0)
			if !hasBest || val > bestVal {
				hasBest = true
				bestVal = val
				best = Action{Type: "shoot", Target: tgt}
			}
		}
	}

	dist, avail := b.ReachableHexes(stack)
	hasMelee := false
	meleeVal := 0.0
	melee := Action{}
	for _, tgt := range enemies {
		for _, h := range avail {
			if !b.MeleeFrom(stack, h, tgt) {
				continue
			}
			md := 0
			if h != stack.Position && dist[h] < InfiniteDist {
				md = dist[h]
			}
			val, _ := b.evaluateAttack(stack, tgt, false, h, md)
			better := !hasMelee
			if hasMelee {
				better = val > meleeVal+1e-9 || (math.Abs(val-meleeVal) <= 1e-9 && md < melee.MoveDistance)
			}
			if better {
				hasMelee = true
				meleeVal = val
				melee = Action{Type: "melee", Target: tgt, Pos: h, MoveDistance: md}
			}
		}
	}
	if hasMelee && (!hasBest || meleeVal > bestVal) {
		hasBest = true
		bestVal = meleeVal
		best = melee
	} else if hasMelee && hasBest && math.Abs(meleeVal-bestVal) < 1e-9 && melee.MoveDistance == 0 && best.Type != "melee" {
		hasBest = true
		bestVal = meleeVal
		best = melee
	}

	if hasBest && bestVal > IneffectiveScore {
		return best
	}
	if len(avail) > 0 {
		var nearest *Stack
		nearDist := math.MaxInt
		for _, e := range enemies {
			if d := b.Field.Distance(stack.Position, e.Position); d < nearDist {
				nearDist = d
				nearest = e
			}
		}
		if nearest != nil {
			var tgtHexes []Hex
			for _, h := range nearest.Hexes(nearest.Position) {
				if b.Field.Valid(h) {
					tgtHexes = append(tgtHexes, h)
				}
			}
			hasBH := false
			bestHex := Invalid
			bestD := 0
			for _, h := range avail {
				d := 999
				if len(tgtHexes) > 0 {
					d = math.MaxInt
					for _, th := range tgtHexes {
						if dd := b.Field.Distance(h, th); dd < d {
							d = dd
						}
					}
				}
				if !hasBH || d < bestD {
					hasBH = true
					bestD = d
					bestHex = h
				}
			}
			curD := 999
			if len(tgtHexes) > 0 {
				curD = math.MaxInt
				for _, th := range tgtHexes {
					if dd := b.Field.Distance(stack.Position, th); dd < curD {
						curD = dd
					}
				}
			}
			if hasBH && bestHex != stack.Position && bestD < curD {
				return Action{Type: "move", Pos: bestHex, Distance: bestD}
			}
		}
	}
	if !stack.Waited {
		return Action{Type: "wait"}
	}
	return Action{Type: "defend"}
}

type stateProxy struct {
	creature         *Creature
	maxHealth        int
	totalHP          int
	baseCount        int
	side             Side
	bonuses          *BonusBag
	position         Hex
	field            *Field
	retaliationsLeft int
}

func cloneState(src *Stack) *stateProxy {
	return &stateProxy{creature: src.Creature, maxHealth: src.MaxHealth, totalHP: src.TotalHP,
		baseCount: src.BaseCount, side: src.Side, bonuses: src.Bonuses, position: src.Position,
		field: src.Field, retaliationsLeft: src.RetaliationsLeft}
}

func (p *stateProxy) alive() bool { return p.totalHP > 0 }
func (p *stateProxy) useRetaliation() {
	if p.retaliationsLeft > 0 {
		p.retaliationsLeft--
	}
}
func (p *stateProxy) availableHealth() int {
	if p.totalHP < 0 {
		return 0
	}
	return p.totalHP
}
func (p *stateProxy) damage(amount int) int {
	if amount <= 0 {
		return 0
	}
	applied := amount
	if applied > p.totalHP {
		applied = p.totalHP
	}
	p.totalHP -= applied
	return applied
}
func (p *stateProxy) ableToRetaliate() bool {
	if !p.alive() || p.bonuses.NoRetaliation {
		return false
	}
	if p.bonuses.UnlimitedRetaliations || p.retaliationsLeft < 0 {
		return true
	}
	return p.retaliationsLeft > 0
}
func (p *stateProxy) asCombatant() *Combatant {
	c := &Combatant{Creature: p.creature, MaxHealth: p.maxHealth, TotalHP: p.totalHP,
		BaseCount: p.baseCount, Side: p.side, Bonuses: p.bonuses, Position: p.position, Field: p.field}
	if p.bonuses.UnlimitedRetaliations || p.retaliationsLeft < 0 {
		c.RetaliationsLeft = -1
	} else {
		c.RetaliationsLeft = p.retaliationsLeft
	}
	return c
}

// evaluateAttack is AttackPossibility::evaluate (single target): returns the
// (defenderReduce - attackerReduce) score and the dealt damage estimate.
func (b *Battle) evaluateAttack(stack, target *Stack, shooting bool, pos Hex, moveDistance int) (float64, int) {
	attPos := pos
	if attPos == Invalid {
		attPos = stack.Position
	}
	info := NewAttackInfo(stack.Combatant, target.Combatant, moveDistance, shooting, attPos, target.Position)
	rng := CalculateDmgRange(info, b.Cfg)
	dealt := 0
	if rng.Max > 0 {
		dealt = (rng.Min + rng.Max) / 2
		if dealt < 1 {
			dealt = 1
		}
	}
	if dealt > target.AvailableHealth() {
		dealt = target.AvailableHealth()
	}
	total := stack.TotalAttacks(shooting)
	defenderReduce, attackerReduce := 0.0, 0.0
	dState := cloneState(target)
	aState := cloneState(stack)
	for i := 0; i < total; i++ {
		if !aState.alive() || !dState.alive() {
			break
		}
		defenderReduce += b.CalculateDamageReduce(stack, target, dealt)
		dState.damage(dealt)
		if !shooting && i == 0 && dState.ableToRetaliate() && !stack.Bonuses.BlocksRetaliation && aState.alive() {
			rinfo := NewAttackInfo(target.Combatant, stack.Combatant, 0, false, target.Position, attPos)
			rr := CalculateDmgRange(rinfo, b.Cfg)
			rdealt := 0
			if rr.Max > 0 {
				rdealt = (rr.Min + rr.Max) / 2
				if rdealt < 1 {
					rdealt = 1
				}
			}
			if rdealt > aState.availableHealth() {
				rdealt = aState.availableHealth()
			}
			attackerReduce += b.CalculateDamageReduce(target, stack, rdealt)
			aState.damage(rdealt)
			dState.useRetaliation()
		}
	}
	return defenderReduce - attackerReduce, dealt
}

// CastPolicy wraps a base policy with scripted hero casts: before the first
// stack of a side acts in a round, the next matching CastRule (if any) is
// offered as a "cast" action; the Battle then calls Choose again for the
// real action.
type CastPolicy struct {
	Base  Policy
	Rules []CastRule
}

// Choose implements Policy.
func (c *CastPolicy) Choose(b *Battle, stack *Stack) Action {
	for _, r := range c.Rules {
		if r.Side != stack.Side || r.Round != b.Round {
			continue
		}
		if b.Casts[r.Side] >= b.Options.CastsPerRound {
			continue
		}
		key := castKey(r) + "|" + itoa(b.Round)
		if c.castDone(b, key) {
			continue
		}
		var target *Stack
		if r.Target >= 0 {
			for _, s := range b.Alive(nil) {
				if s.Side != r.Side && s.Slot == r.Target {
					target = s
				}
			}
		} else if r.Target < -1 {
			// -2.. = own stack slot = -2 - slot
			slot := -2 - r.Target
			for _, s := range b.Alive(nil) {
				if s.Side == r.Side && s.Slot == slot {
					target = s
				}
			}
		}
		if r.Target >= 0 && target == nil {
			continue
		}
		if r.Target < -1 && target == nil {
			continue
		}
		if b.Heroes[r.Side] == nil || b.Mana[r.Side] < SpellManaCost[r.Spell] {
			continue
		}
		c.markCast(b, key)
		return Action{Type: "cast", Side: r.Side, Spell: r.Spell, Mastery: r.Mastery, CastTarget: target}
	}
	return c.Base.Choose(b, stack)
}

func castKey(r CastRule) string {
	return r.Spell + "|" + r.Mastery + "|" + itoa(int(r.Side)) + "|" + itoa(r.Round) + "|" + itoa(r.Target)
}

func itoa(v int) string {
	if v == 0 {
		return "0"
	}
	neg := v < 0
	if neg {
		v = -v
	}
	var buf [20]byte
	i := len(buf)
	for v > 0 {
		i--
		buf[i] = byte('0' + v%10)
		v /= 10
	}
	if neg {
		i--
		buf[i] = '-'
	}
	return string(buf[i:])
}

// castDone/markCast keep per-battle state keyed by the rule identity.
func (c *CastPolicy) castDone(b *Battle, key string) bool {
	if b.policyState == nil {
		return false
	}
	return b.policyState[key]
}

func (c *CastPolicy) markCast(b *Battle, key string) {
	if b.policyState == nil {
		b.policyState = map[string]bool{}
	}
	b.policyState[key] = true
}

// SortedSlots returns the stack slots of a side ordered by slot.
func SortedSlots(stacks []*Stack) []*Stack {
	out := append([]*Stack(nil), stacks...)
	sort.Slice(out, func(i, j int) bool { return out[i].Slot < out[j].Slot })
	return out
}
