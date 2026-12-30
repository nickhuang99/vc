package qb

import "math"

// Damage formula constants (VCMI 1.7.5 gameConfig.json:606-612; VC spec §5.3).
const (
	AttackFactor        = 0.05
	AttackFactorCap     = 4.0
	DefenseFactor       = 0.025
	DefenseFactorCap    = 0.70
	ShootingPenaltyDist = 10
)

// Config carries the four tunables plus the battlefield geometry.
type Config struct {
	AttackFactor  float64
	AttackCap     float64
	DefenseFactor float64
	DefenseCap    float64
	Field         *Field
}

// DefaultConfig mirrors the VCMI 1.7.5 constants on the 17x11 field.
var DefaultConfig = Config{AttackFactor, AttackFactorCap, DefenseFactor, DefenseFactorCap, nil}

func (c Config) field() *Field {
	if c.Field == nil {
		return DefaultField
	}
	return c.Field
}

// Roller is the random source interface. It is nil in deterministic mode
// (seed == 0): actual damage is (dmin+dmax)/2, matching the gohe baseline.
type Roller interface {
	// IntInclusive returns a uniform integer in [lo, hi] inclusive.
	IntInclusive(lo, hi int) int
}

// SplitMix64 is a deterministic 64-bit PRNG (seed != 0 random mode).
type SplitMix64 struct{ state uint64 }

// NewSplitMix64 seeds the PRNG.
func NewSplitMix64(seed uint64) *SplitMix64 { return &SplitMix64{state: seed} }

// Next returns the next 64-bit value.
func (s *SplitMix64) Next() uint64 {
	s.state += 0x9e3779b97f4a7c15
	z := s.state
	z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9
	z = (z ^ (z >> 27)) * 0x94d049bb133111eb
	return z ^ (z >> 31)
}

// IntInclusive returns a uniform integer in [lo, hi] inclusive.
func (s *SplitMix64) IntInclusive(lo, hi int) int {
	if hi <= lo {
		return lo
	}
	span := uint64(hi-lo) + 1
	// rejection sampling: accept only values below the largest multiple of span
	thresh := (^uint64(0) / span) * span
	for {
		v := s.Next()
		if v < thresh {
			return lo + int(v%span)
		}
	}
}

// AttackInfo is one strike's inputs.
type AttackInfo struct {
	Attacker       *Combatant
	Defender       *Combatant
	ChargeDistance int
	Shooting       bool
	Lucky          bool
	Unlucky        bool
	DeathBlow      bool
	DoubleDamage   bool
	AttackerPos    Hex
	DefenderPos    Hex
	Field          *Field
	// AttackerQty is the attacker's stack count at strike time (random-mode
	// dice count n = min(10, attackerQty), VC spec §5.4).
	AttackerQty int
}

// NewAttackInfo builds an AttackInfo over the attacker's field.
func NewAttackInfo(a, d *Combatant, charge int, shooting bool, attackerPos, defenderPos Hex) AttackInfo {
	f := a.Field
	if f == nil {
		f = DefaultField
	}
	return AttackInfo{Attacker: a, Defender: d, ChargeDistance: charge, Shooting: shooting,
		AttackerPos: attackerPos, DefenderPos: defenderPos, Field: f, AttackerQty: a.Count()}
}

func (i AttackInfo) field() *Field {
	if i.Field != nil {
		return i.Field
	}
	return DefaultField
}

// Reverse swaps attacker and defender (for the retaliation estimate).
func (i AttackInfo) Reverse() AttackInfo {
	r := i
	r.Attacker, r.Defender = i.Defender, i.Attacker
	r.AttackerPos, r.DefenderPos = i.DefenderPos, i.AttackerPos
	r.AttackerQty = i.Defender.Count()
	return r
}

// Combatant is the stack state the damage formula reads.
type Combatant struct {
	Creature         *Creature
	MaxHealth        int
	TotalHP          int
	BaseCount        int
	Side             Side
	Bonuses          *BonusBag
	UnitID           int
	Position         Hex
	RetaliationsLeft int // -1 = unlimited
	Field            *Field
	Defending        bool
	Waited           bool
}

// Count is ceil(totalHP/maxHP) (0 when dead).
func (c *Combatant) Count() int {
	if c.TotalHP <= 0 {
		return 0
	}
	return (c.TotalHP + c.MaxHealth - 1) / c.MaxHealth
}

// FirstHPLeft is the top unit's remaining HP (maxHP when divisible).
func (c *Combatant) FirstHPLeft() int {
	if c.TotalHP <= 0 {
		return 0
	}
	if rem := c.TotalHP % c.MaxHealth; rem != 0 {
		return rem
	}
	return c.MaxHealth
}

// Alive reports totalHP > 0.
func (c *Combatant) Alive() bool { return c.TotalHP > 0 }

// AvailableHealth is max(0, totalHP).
func (c *Combatant) AvailableHealth() int {
	if c.TotalHP < 0 {
		return 0
	}
	return c.TotalHP
}

// Damage applies amount (clipped) and returns what was applied.
func (c *Combatant) Damage(amount int) int {
	if amount <= 0 {
		return 0
	}
	applied := amount
	if applied > c.TotalHP {
		applied = c.TotalHP
	}
	c.TotalHP -= applied
	return applied
}

// Attack is the effective attack (creature + primary, floor 0).
func (c *Combatant) Attack() int {
	a := c.Creature.Attack + c.Bonuses.PrimaryAttack
	if a < 0 {
		a = 0
	}
	return a
}

// Defense is the effective defense (creature + primary, floor 0).
func (c *Combatant) Defense() int {
	d := c.Creature.Defense + c.Bonuses.PrimaryDefense
	if d < 0 {
		d = 0
	}
	return d
}

// MinDamage, MaxDamage are the per-unit damage bounds.
func (c *Combatant) MinDamage() int { return c.Creature.DmgMin }
func (c *Combatant) MaxDamage() int { return c.Creature.DmgMax }

// IsShooter reports whether the stack is a shooter (shots bonus or creature flag).
func (c *Combatant) IsShooter() bool { return c.Bonuses.Shots > 0 || c.Creature.Shooter }

// CanShoot reports remaining shots and forgetfulness.
func (c *Combatant) CanShoot() bool {
	total := c.Creature.Shots + c.Bonuses.Shots
	if total <= 0 || total-c.Bonuses.ShotsUsed < 1 {
		return false
	}
	if f := c.Bonuses.Forgetful; f != nil && *f > 1 {
		return false
	}
	return true
}

// RetaliationsTotal is other retaliations + 1, 0 for none, -1 unlimited.
func (c *Combatant) RetaliationsTotal() int {
	if c.Bonuses.NoRetaliation {
		return 0
	}
	if c.Bonuses.UnlimitedRetaliations {
		return -1
	}
	return 1 + c.Bonuses.AdditionalRetaliation
}

// AbleToRetaliate reports whether the stack can still retaliate.
func (c *Combatant) AbleToRetaliate() bool {
	if !c.Alive() {
		return false
	}
	t := c.RetaliationsTotal()
	if t == 0 {
		return false
	}
	if t < 0 {
		return true
	}
	return c.RetaliationsLeft > 0
}

// UseRetaliation spends one retaliation (unlimited stays -1).
func (c *Combatant) UseRetaliation() {
	if c.RetaliationsLeft > 0 {
		c.RetaliationsLeft--
	}
}

// ResetRound resets per-round counters.
func (c *Combatant) ResetRound() {
	c.RetaliationsLeft = c.RetaliationsTotal()
	c.Waited = false
	c.Defending = false
}

// Speed is the base speed with stacks-speed bonus.
func (c *Combatant) Speed() int {
	s := c.Creature.Speed + c.Bonuses.StacksSpeed
	if s < 0 {
		s = 0
	}
	return s
}

// TotalAttacks is 1 + add_attacks_melee|ranged (VCMI getTotalAttacks).
func (c *Combatant) TotalAttacks(ranged bool) int {
	extra := c.Bonuses.AddAttacksMelee
	if ranged {
		extra = c.Bonuses.AddAttacksRanged
	}
	return 1 + extra
}

// DoubleWide reports the creature trait.
func (c *Combatant) DoubleWide() bool { return c.Creature.DoubleWide }

// Hexes are the hexes this stack occupies at pos.
func (c *Combatant) Hexes(pos Hex) []Hex {
	f := c.Field
	if f == nil {
		f = DefaultField
	}
	return f.UnitHexes(pos, c.DoubleWide(), c.Side)
}

// NewCombatant builds a Combatant with totalHP = maxHP*count.
func NewCombatant(cr *Creature, count int, side Side, b *BonusBag, unitID int) *Combatant {
	if b == nil {
		b = NewBonusBag()
	}
	mh := cr.Health + b.StackHealth
	if mh < 1 {
		mh = 1
	}
	c := &Combatant{Creature: cr, MaxHealth: mh, BaseCount: count, Side: side, Bonuses: b, UnitID: unitID, Position: Invalid, Field: DefaultField}
	c.TotalHP = mh * count
	c.RetaliationsLeft = c.RetaliationsTotal()
	return c
}

// ---- the 11 attack factors + 11 defense factors (ORDER IS THE CONTRACT) ----

// AttackFactorNames names the 11 attack factors in contract order.
var AttackFactorNames = []string{
	"skill", "offense_archery", "bless", "luck", "jousting",
	"from_back", "death_blow", "double_damage", "hate_creature", "hate_trait", "revenge",
}

// DefenseFactorNames names the 11 defense factors in contract order.
var DefenseFactorNames = []string{
	"skill", "armorer", "magic_shield", "range_penalties", "obstacle",
	"blind_paralysis", "unlucky", "forgetfulness", "petrification", "magic", "mind",
}

// BaseDamageSingle is the per-unit damage before bless/curse.
func BaseDamageSingle(info AttackInfo) (int, int) {
	mn, mx := info.Attacker.MinDamage(), info.Attacker.MaxDamage()
	if mn > mx {
		mn, mx = mx, mn
	}
	return mn, mx
}

// BaseDamageBlessCurse applies bless/curse (AlwaysMax/AlwaysMin).
func BaseDamageBlessCurse(info AttackInfo) (int, int) {
	b := info.Attacker.Bonuses
	curseVal, blessVal := b.AlwaysMinDamage, b.AlwaysMaxDamage
	cursePresent := b.AlwaysMinPresent || curseVal != 0
	blessPresent := b.AlwaysMaxPresent || blessVal != 0
	additive := blessVal - curseVal
	mn, mx := BaseDamageSingle(info)
	modMn := maxInt(1, mn+additive)
	modMx := maxInt(1, mx+additive)
	switch {
	case cursePresent && blessPresent:
		return modMn, modMx
	case cursePresent:
		return modMn, modMn
	case blessPresent:
		return modMx, modMx
	}
	return modMn, modMx
}

// BaseDamageStack multiplies by the attacker's stack count.
func BaseDamageStack(info AttackInfo) (int, int) {
	count := info.Attacker.Count()
	mn, mx := BaseDamageBlessCurse(info)
	return mn * count, mx * count
}

// ActorAttackBase is the attacker's effective attack.
func ActorAttackBase(info AttackInfo) int { return info.Attacker.Attack() }

// ActorAttackIgnored is the defender's ENEMY_ATTACK_REDUCTION applied to attack.
func ActorAttackIgnored(info AttackInfo) int {
	pct := info.Defender.Bonuses.EnemyAttackReduction
	if pct > 0 {
		base := ActorAttackBase(info)
		red := (base * pct) / 100
		if red > base {
			red = base
		}
		return -red
	}
	return 0
}

// SlayerLevelPower is the slayer power per mastery level (0 in the base model).
var SlayerLevelPower = map[int]int{0: 0, 1: 0, 2: 0, 3: 0}

// ActorAttackSlayer is the slayer bonus (KING units).
func ActorAttackSlayer(info AttackInfo) int {
	if info.Defender.Bonuses.King == 0 || info.Attacker.Bonuses.SlayerLevel == nil {
		return 0
	}
	return SlayerLevelPower[*info.Attacker.Bonuses.SlayerLevel]
}

// ActorAttackEffective is base + slayer + ignored.
func ActorAttackEffective(info AttackInfo) int {
	return ActorAttackBase(info) + ActorAttackSlayer(info) + ActorAttackIgnored(info)
}

// TargetDefenseBase is the defender's effective defense.
func TargetDefenseBase(info AttackInfo) int { return info.Defender.Defense() }

// TargetDefenseIgnored applies the attacker's ENEMY_DEFENCE_REDUCTION.
func TargetDefenseIgnored(info AttackInfo) int {
	pct := float64(info.Attacker.Bonuses.EnemyDefenceReduction) / 100.0
	if pct > 0 {
		base := TargetDefenseBase(info)
		red := int(math.Floor(pct*float64(base))) + 1
		if red > base {
			red = base
		}
		return -red
	}
	return 0
}

// TargetDefenseEffective is base + ignored.
func TargetDefenseEffective(info AttackInfo) int {
	return TargetDefenseBase(info) + TargetDefenseIgnored(info)
}

// AttackSkillFactor: attack advantage -> min(0.05*adv, 4.0).
func AttackSkillFactor(info AttackInfo, cfg Config) float64 {
	if adv := ActorAttackEffective(info) - TargetDefenseEffective(info); adv > 0 {
		return math.Min(cfg.AttackFactor*float64(adv), cfg.AttackCap)
	}
	return 0
}

// AttackBlessFactor is GeneralDamagePremy/100.
func AttackBlessFactor(info AttackInfo) float64 {
	return float64(info.Attacker.Bonuses.GeneralDamagePremy) / 100.0
}

// AttackOffenseArcheryFactor is the offence/archery skill percentage.
func AttackOffenseArcheryFactor(info AttackInfo) float64 {
	if info.Shooting {
		return float64(info.Attacker.Bonuses.PctDamageBoostRanged) / 100.0
	}
	return float64(info.Attacker.Bonuses.PctDamageBoostMelee) / 100.0
}

// AttackLuckFactor is 1.0 on a lucky strike.
func AttackLuckFactor(info AttackInfo) float64 {
	if info.Lucky {
		return 1.0
	}
	return 0
}

// AttackDeathBlowFactor is 1.0 on a death blow.
func AttackDeathBlowFactor(info AttackInfo) float64 {
	if info.DeathBlow {
		return 1.0
	}
	return 0
}

// AttackDoubleDamageFactor is BonusDamagePercentage/100 on double damage.
func AttackDoubleDamageFactor(info AttackInfo) float64 {
	if info.DoubleDamage {
		return float64(info.Attacker.Bonuses.BonusDamagePercentage) / 100.0
	}
	return 0
}

// AttackJoustingFactor is chargeDistance*jousting/100 (charge immune cancels).
func AttackJoustingFactor(info AttackInfo) float64 {
	if info.ChargeDistance > 0 && info.Attacker.Bonuses.Jousting != 0 && !info.Defender.Creature.ChargeImmunity {
		return float64(info.ChargeDistance*info.Attacker.Bonuses.Jousting) / 100.0
	}
	return 0
}

// AttackFromBackFactor is the VULNERABLE_FROM_BACK bonus when striking from behind.
func AttackFromBackFactor(info AttackInfo) float64 {
	v := info.Defender.Bonuses.VulnerableFromBack
	if v == 0 {
		return 0
	}
	ap, dp := info.AttackerPos, info.DefenderPos
	if ap == Invalid {
		ap = info.Attacker.Position
	}
	if dp == Invalid {
		dp = info.Defender.Position
	}
	if info.field().IsToReverse(ap, info.Attacker.Side, dp, info.Defender.DoubleWide(), info.Attacker.DoubleWide(), info.Defender.Side) {
		return float64(v) / 100.0
	}
	return 0
}

// AttackHateCreatureFactor is the attacker's HATE value against the defender's key.
func AttackHateCreatureFactor(info AttackInfo) float64 {
	if v, ok := info.Attacker.Bonuses.Hates[info.Defender.Creature.Key]; ok {
		return float64(v) / 100.0
	}
	return 0
}

// AttackHateTraitFactor is the sum of HATES_TRAIT values the defender qualifies for.
func AttackHateTraitFactor(info AttackInfo) float64 {
	total := 0
	for trait, val := range info.Attacker.Bonuses.HatesTraits {
		switch trait {
		case "mind_immunity", "MindImmunity":
			if info.Defender.Bonuses.MindImmunity {
				total += val
			}
		}
	}
	return float64(total) / 100.0
}

// AttackRevengeFactor is the REVENGE bonus sqrt((baseCount+1)*maxHP/(hp+maxHP)-1).
func AttackRevengeFactor(info AttackInfo) float64 {
	if info.Attacker.Bonuses.Revenge {
		inner := float64((info.Attacker.BaseCount+1)*info.Attacker.MaxHealth)/float64(info.Attacker.AvailableHealth()+info.Attacker.MaxHealth) - 1.0
		if inner > 0 {
			return math.Sqrt(inner)
		}
	}
	return 0
}

// DefenseSkillFactor: defense advantage -> min(0.025*adv, 0.70).
func DefenseSkillFactor(info AttackInfo, cfg Config) float64 {
	if adv := TargetDefenseEffective(info) - ActorAttackEffective(info); adv > 0 {
		return math.Min(cfg.DefenseFactor*float64(adv), cfg.DefenseCap)
	}
	return 0
}

// DefenseArmorerFactor is GeneralDamageReductionAll/100.
func DefenseArmorerFactor(info AttackInfo) float64 {
	return float64(info.Defender.Bonuses.GeneralDamageReductionAll) / 100.0
}

// DefenseMagicShieldFactor is the ranged/melee magic shield reduction.
func DefenseMagicShieldFactor(info AttackInfo) float64 {
	b := info.Defender.Bonuses
	if info.Shooting {
		return float64(b.GeneralDamageReductionRanged) / 100.0
	}
	return float64(b.GeneralDamageReductionMelee) / 100.0
}

// BattleHasDistancePenalty is the >10 hex shooting distance penalty predicate.
func BattleHasDistancePenalty(attacker, defender *Combatant, attackerPos, defenderPos Hex, field *Field) bool {
	if field == nil {
		field = DefaultField
	}
	b := attacker.Bonuses
	if b.NoDistancePenalty {
		return false
	}
	if attackerPos == Invalid {
		attackerPos = attacker.Position
	}
	if defenderPos == Invalid {
		defenderPos = defender.Position
	}
	if defender != nil {
		rng := ShootingPenaltyDist
		if b.LimitedShootingRange != nil {
			rng = *b.LimitedShootingRange
		}
		for _, h := range defender.Hexes(defenderPos) {
			if field.Distance(attackerPos, h) <= rng {
				return false
			}
		}
		return true
	}
	return field.Distance(attackerPos, defenderPos) > ShootingPenaltyDist
}

// DefenseRangePenaltiesFactor is 0.5 for far shots / advanced air shield / shooter melee.
func DefenseRangePenaltiesFactor(info AttackInfo) float64 {
	if info.Shooting {
		ap, dp := info.AttackerPos, info.DefenderPos
		if ap == Invalid {
			ap = info.Attacker.Position
		}
		if dp == Invalid {
			dp = info.Defender.Position
		}
		if BattleHasDistancePenalty(info.Attacker, info.Defender, ap, dp, info.field()) || info.Defender.Bonuses.FlagAdvancedAirShield {
			return 0.5
		}
		return 0
	}
	if info.Attacker.IsShooter() && !info.Attacker.Bonuses.NoMeleePenalty {
		return 0.5
	}
	return 0
}

// DefenseObstacleFactor is the wall penalty (no fortifications modelled: 0).
func DefenseObstacleFactor(info AttackInfo) float64 { return 0 }

// DefenseUnluckyFactor is 0.5 on an unlucky strike.
func DefenseUnluckyFactor(info AttackInfo) float64 {
	if info.Unlucky {
		return 0.5
	}
	return 0
}

// DefenseBlindParalysisFactor is GENERAL_ATTACK_REDUCTION/100.
func DefenseBlindParalysisFactor(info AttackInfo) float64 {
	return float64(info.Attacker.Bonuses.BlindParalysis) / 100.0
}

// DefenseForgetfulnessFactor is 0.5 when a forgetful shooter fires.
func DefenseForgetfulnessFactor(info AttackInfo) float64 {
	if info.Shooting {
		if f := info.Attacker.Bonuses.Forgetful; f != nil && (*f == 0 || *f == 1) {
			return 0.5
		}
	}
	return 0
}

// DefensePetrificationFactor is the spell-effect damage reduction.
func DefensePetrificationFactor(info AttackInfo) float64 {
	return float64(info.Defender.Bonuses.GeneralDamageReductionSpell) / 100.0
}

// DefenseMagicFactor is magicElemental vs level-5+ spell immunity.
func DefenseMagicFactor(info AttackInfo) float64 {
	if info.Attacker.Creature.Key == "magicElemental" && info.Defender.Bonuses.LevelSpellImmunity >= 5 {
		return 0.5
	}
	return 0
}

// DefenseMindFactor is psychicElemental vs mind immunity.
func DefenseMindFactor(info AttackInfo) float64 {
	if info.Attacker.Creature.Key == "psychicElemental" && info.Defender.Bonuses.MindImmunity {
		return 0.5
	}
	return 0
}

// AttackFactors returns the 11 attack factors in contract order.
func AttackFactors(info AttackInfo, cfg Config) []float64 {
	return []float64{
		AttackSkillFactor(info, cfg),
		AttackOffenseArcheryFactor(info),
		AttackBlessFactor(info),
		AttackLuckFactor(info),
		AttackJoustingFactor(info),
		AttackFromBackFactor(info),
		AttackDeathBlowFactor(info),
		AttackDoubleDamageFactor(info),
		AttackHateCreatureFactor(info),
		AttackHateTraitFactor(info),
		AttackRevengeFactor(info),
	}
}

// DefenseFactors returns the 11 defense factors in contract order.
func DefenseFactors(info AttackInfo, cfg Config) []float64 {
	return []float64{
		DefenseSkillFactor(info, cfg),
		DefenseArmorerFactor(info),
		DefenseMagicShieldFactor(info),
		DefenseRangePenaltiesFactor(info),
		DefenseObstacleFactor(info),
		DefenseBlindParalysisFactor(info),
		DefenseUnluckyFactor(info),
		DefenseForgetfulnessFactor(info),
		DefensePetrificationFactor(info),
		DefenseMagicFactor(info),
		DefenseMindFactor(info),
	}
}

// DamageCap is the DAMAGE_RECEIVED_CAP (maxHP*pct/100); ok=false means no cap.
func DamageCap(info AttackInfo) (int, bool) {
	pct := info.Defender.Bonuses.DamageReceivedCap
	if pct <= 0 {
		return 0, false
	}
	return info.Defender.MaxHealth * pct / 100, true
}

// Casualties is the minimum kills for damageDealt.
func Casualties(damageDealt int, defender *Combatant) int {
	if damageDealt < defender.FirstHPLeft() {
		return 0
	}
	k := 1 + (damageDealt-defender.FirstHPLeft())/defender.MaxHealth
	if c := defender.Count(); k > c {
		k = c
	}
	return k
}

// Range is the calculateDmgRange result.
type Range struct {
	Min, Max, KillsMin, KillsMax int
}

// CalculateDmgRange computes the per-strike damage range:
//
//	base = per-unit damage (bless/curse) * attacker count
//	attack_total  = 1 + Σ attack factors   (11, additive)
//	defense_total = Π (1 - min(1, f))      (11, multiplicative)
//	dmg = max(1, floor(base * attack_total * defense_total)), then capped
func CalculateDmgRange(info AttackInfo, cfg Config) Range {
	baseMin, baseMax := BaseDamageStack(info)
	attackTotal := 1.0
	for _, f := range AttackFactors(info, cfg) {
		attackTotal += f
	}
	defenseTotal := 1.0
	for _, f := range DefenseFactors(info, cfg) {
		defenseTotal *= 1 - math.Min(1.0, f)
	}
	resulting := attackTotal * defenseTotal
	dmin := maxInt(1, int(math.Floor(float64(baseMin)*resulting)))
	dmax := maxInt(1, int(math.Floor(float64(baseMax)*resulting)))
	if cap, ok := DamageCap(info); ok {
		if dmin > cap {
			dmin = cap
		}
		if dmax > cap {
			dmax = cap
		}
	}
	return Range{Min: dmin, Max: dmax, KillsMin: Casualties(dmin, info.Defender), KillsMax: Casualties(dmax, info.Defender)}
}

// AverageDamage is the deterministic per-strike damage (floor((min+max)/2), min 1).
func AverageDamage(info AttackInfo, cfg Config) int {
	r := CalculateDmgRange(info, cfg)
	return ActualDamage(nil, r, info.Attacker.Count())
}

// ActualDamage resolves one strike's damage from its range:
//   - rng == nil (seed 0, deterministic): max(1, (Min+Max)/2) — gohe baseline
//   - rng != nil (seed != 0, random): Min==Max → Min; else average of
//     n = min(10, attackerQty) inclusive uniform rolls in [Min, Max].
func ActualDamage(rng Roller, r Range, attackerQty int) int {
	if rng == nil {
		d := (r.Min + r.Max) / 2
		if d < 1 {
			d = 1
		}
		return d
	}
	if r.Max <= r.Min {
		return r.Min
	}
	n := attackerQty
	if n > 10 {
		n = 10
	}
	if n < 1 {
		n = 1
	}
	sum := 0
	for i := 0; i < n; i++ {
		sum += rng.IntInclusive(r.Min, r.Max)
	}
	return sum / n
}

func maxInt(a, b int) int {
	if a > b {
		return a
	}
	return b
}
