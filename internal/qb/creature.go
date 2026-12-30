package qb

import (
	_ "embed"
	"encoding/json"
	"errors"
	"fmt"
	"os"
	"sort"
	"strings"
)

// Creature is one row of the static creature table (same data snapshot as
// gohe internal/battlesim/damage/creatures.json, sha256 in creatures.json.sha256).
type Creature struct {
	ID                    int      `json:"id"`
	Key                   string   `json:"key"`
	Name                  string   `json:"name"`
	Faction               string   `json:"faction"`
	Level                 int      `json:"level"`
	Attack                int      `json:"attack"`
	Defense               int      `json:"defense"`
	DmgMin                int      `json:"dmg_min"`
	DmgMax                int      `json:"dmg_max"`
	Health                int      `json:"health"`
	Speed                 int      `json:"speed"`
	Shooter               bool     `json:"shooter"`
	Shots                 int      `json:"shots"`
	Flying                bool     `json:"flying"`
	DoubleWide            bool     `json:"double_wide"`
	NoMeleePenalty        bool     `json:"no_melee_penalty"`
	NoDistancePenalty     bool     `json:"no_distance_penalty"`
	BlocksRetaliation     bool     `json:"blocks_retaliation"`
	AdditionalRetaliation int      `json:"additional_retaliation"`
	AdditionalAttacks     int      `json:"additional_attacks"`
	AddAttacksMelee       int      `json:"add_attacks_melee"`
	AddAttacksRanged      int      `json:"add_attacks_ranged"`
	UnlimitedRetaliations bool     `json:"unlimited_retaliations"`
	ChargeImmunity        bool     `json:"charge_immunity"`
	EnemyAttackReduction  int      `json:"enemy_attack_reduction"`
	EnemyDefenceReduction int      `json:"enemy_defence_reduction"`
	Jousting              int      `json:"jousting"`
	LevelSpellImmunity    int      `json:"level_spell_immunity"`
	MindImmunity          bool     `json:"mind_immunity"`
	AIValue               int      `json:"ai_value"`
	Rare                  bool     `json:"rare"`
	Hates                 []string `json:"hates"`
}

//go:embed creatures.json
var embeddedCreatures []byte

//go:embed creatures.json.sha256
var embeddedCreaturesSHA256 string

// Table is the loaded creature catalog.
type Table struct {
	byID  map[string]*Creature
	order []string
}

// CreaturesDigest returns the sha256 hex recorded next to the embedded table.
func CreaturesDigest() string { return strings.TrimSpace(embeddedCreaturesSHA256) }

// LoadTable parses the embedded creature table (VC_CREATURES env overrides).
func LoadTable() (*Table, error) {
	data := embeddedCreatures
	if p := os.Getenv("VC_CREATURES"); p != "" {
		b, err := os.ReadFile(p)
		if err != nil {
			return nil, fmt.Errorf("reading VC_CREATURES: %w", err)
		}
		data = b
	}
	return ParseTable(data)
}

// ParseTable decodes a creatures.json blob.
func ParseTable(data []byte) (*Table, error) {
	var m map[string]map[string]json.RawMessage
	if err := json.Unmarshal(data, &m); err != nil {
		return nil, err
	}
	t := &Table{byID: make(map[string]*Creature, len(m))}
	for id, raw := range m {
		b, err := json.Marshal(raw)
		if err != nil {
			return nil, err
		}
		var c Creature
		if err := json.Unmarshal(b, &c); err != nil {
			return nil, fmt.Errorf("creature %s: %w", id, err)
		}
		t.byID[id] = &c
		t.order = append(t.order, id)
	}
	sort.Strings(t.order)
	return t, nil
}

// Len reports the creature count.
func (t *Table) Len() int { return len(t.byID) }

// ByNameOrID resolves a numeric id, exact id, or normalized key/name.
func (t *Table) ByNameOrID(key string) (*Creature, error) {
	if c, ok := t.byID[key]; ok {
		return c, nil
	}
	norm := strings.ToLower(strings.ReplaceAll(strings.ReplaceAll(key, " ", ""), "_", ""))
	for _, id := range t.order {
		c := t.byID[id]
		if strings.ToLower(c.Key) == norm || strings.ToLower(strings.ReplaceAll(c.Name, " ", "")) == norm {
			return c, nil
		}
	}
	return nil, errors.New("unknown creature: " + key)
}

// BonusBag is the subset of VCMI's bonus model the damage formula reads.
type BonusBag struct {
	AlwaysMinDamage              int
	AlwaysMaxDamage              int
	AlwaysMinPresent             bool
	AlwaysMaxPresent             bool
	EnemyAttackReduction         int
	SlayerLevel                  *int
	EnemyDefenceReduction        int
	GeneralDamagePremy           int
	PctDamageBoostMelee          int
	PctDamageBoostRanged         int
	BonusDamagePercentage        int
	Jousting                     int
	VulnerableFromBack           int
	Hates                        map[string]int
	HatesTraits                  map[string]int
	Revenge                      bool
	GeneralDamageReductionAll    int
	GeneralDamageReductionMelee  int
	GeneralDamageReductionRanged int
	GeneralDamageReductionSpell  int
	NoMeleePenalty               bool
	NoDistancePenalty            bool
	LimitedShootingRange         *int
	BlindParalysis               int
	Forgetful                    *int
	LevelSpellImmunity           int
	MindImmunity                 bool
	DamageReceivedCap            int
	BlocksRetaliation            bool
	NoRetaliation                bool
	AdditionalRetaliation        int
	UnlimitedRetaliations        bool
	AddAttacksMelee              int
	AddAttacksRanged             int
	PrimaryAttack                int
	PrimaryDefense               int
	StackHealth                  int
	StacksSpeed                  int
	Shots                        int
	ShotsUsed                    int
	SlowPercent                  int
	King                         int
	FlagAdvancedAirShield        bool
}

// NewBonusBag returns an empty bonus bag.
func NewBonusBag() *BonusBag {
	return &BonusBag{Hates: map[string]int{}, HatesTraits: map[string]int{}}
}

// Copy duplicating maps.
func (b *BonusBag) Copy() *BonusBag {
	c := *b
	c.Hates = map[string]int{}
	for k, v := range b.Hates {
		c.Hates[k] = v
	}
	c.HatesTraits = map[string]int{}
	for k, v := range b.HatesTraits {
		c.HatesTraits[k] = v
	}
	return &c
}

// CreatureBonuses translates the creature's flags into a BonusBag.
func CreatureBonuses(t *Table, c *Creature) *BonusBag {
	b := NewBonusBag()
	b.NoMeleePenalty = c.NoMeleePenalty
	b.NoDistancePenalty = c.NoDistancePenalty
	b.BlocksRetaliation = c.BlocksRetaliation
	b.AdditionalRetaliation = c.AdditionalRetaliation
	b.UnlimitedRetaliations = c.UnlimitedRetaliations
	b.AddAttacksMelee = c.AddAttacksMelee
	b.AddAttacksRanged = c.AddAttacksRanged
	b.Jousting = c.Jousting
	b.EnemyDefenceReduction = c.EnemyDefenceReduction
	b.EnemyAttackReduction = c.EnemyAttackReduction
	b.LevelSpellImmunity = c.LevelSpellImmunity
	b.MindImmunity = c.MindImmunity
	for _, h := range c.Hates {
		norm := strings.ToLower(strings.ReplaceAll(strings.ReplaceAll(h, "_", ""), " ", ""))
		for _, id := range t.order {
			o := t.byID[id]
			if strings.ToLower(o.Key) == norm {
				b.Hates[o.Key] = 50
			}
		}
		b.Hates[h] = 50
	}
	return b
}

// SkillPct are the three damage-relevant secondary skills (VCMI skills.json).
var SkillPct = map[string]map[string]int{
	"offence": {"basic": 10, "advanced": 20, "expert": 30},
	"archery": {"basic": 10, "advanced": 25, "expert": 50},
	"armorer": {"basic": 5, "advanced": 10, "expert": 15},
}

// SpellBonus are the start-of-battle spell effect values (timed.json).
var SpellBonus = map[string]map[string]int{
	"haste":     {"basic": 3, "advanced": 5, "expert": 5},
	"slow":      {"basic": 25, "advanced": 50, "expert": 50},
	"bless":     {"basic": 0, "advanced": 1, "expert": 1},
	"curse":     {"basic": 0, "advanced": 1, "expert": 1},
	"shield":    {"basic": 30, "advanced": 30, "expert": 30},
	"airShield": {"basic": 30, "advanced": 30, "expert": 30},
	"slayer":    {"basic": 1, "advanced": 2, "expert": 3},
}

// SecondarySkills are the 28 H3 secondary skill names.
var SecondarySkills = []string{
	"pathfinding", "archery", "logistics", "scouting", "diplomacy", "navigation", "leadership", "wisdom",
	"mysticism", "luck", "ballistics", "eagleEye", "necromancy", "estates", "fireMagic", "airMagic",
	"waterMagic", "earthMagic", "scholar", "tactics", "artillery", "learning", "offence", "armorer",
	"intelligence", "sorcery", "resistance", "firstAid",
}

// MasteryLevels are the accepted mastery names.
var MasteryLevels = []string{"none", "basic", "advanced", "expert"}

// Artifact is one carried artifact.
type Artifact struct {
	Name string `json:"name"`
	Slot string `json:"slot,omitempty"`
}

// ArtifactBonus is the slice of an artifact's bonuses the model applies.
type ArtifactBonus struct {
	Attack     int `json:"attack,omitempty"`
	Defense    int `json:"defense,omitempty"`
	SpellPower int `json:"spellpower,omitempty"`
	Knowledge  int `json:"knowledge,omitempty"`
	Speed      int `json:"speed,omitempty"`
}

// ArtifactCatalog is the artifact primary/speed bonus table (VCMI artifacts.json data).
var ArtifactCatalog = map[string]ArtifactBonus{
	"centaurAxe":                  {Attack: 2},
	"blackshardOfTheDeadKnight":   {Attack: 3},
	"greaterGnollsFlail":          {Attack: 4},
	"ogresClubOfHavoc":            {Attack: 5},
	"swordOfHellfire":             {Attack: 6},
	"titansGladius":               {Attack: 12, Defense: -3},
	"shieldOfTheDwarvenLords":     {Defense: 2},
	"shieldOfTheYawningDead":      {Defense: 3},
	"bucklerOfTheGnollKing":       {Defense: 4},
	"targOfTheRampagingOgre":      {Defense: 5},
	"shieldOfTheDamned":           {Defense: 6},
	"sentinelsShield":             {Defense: 12, Attack: -3},
	"helmOfTheAlabasterUnicorn":   {Knowledge: 1},
	"skullHelmet":                 {Knowledge: 2},
	"helmOfChaos":                 {Knowledge: 3},
	"crownOfTheSupremeMagi":       {Knowledge: 4},
	"hellstormHelmet":             {Knowledge: 5},
	"thunderHelmet":               {Knowledge: 10, SpellPower: -2},
	"breastplateOfPetrifiedWood":  {SpellPower: 1},
	"ribCage":                     {SpellPower: 2},
	"scalesOfTheGreaterBasilisk":  {SpellPower: 3},
	"tunicOfTheCyclopsKing":       {SpellPower: 4},
	"breastplateOfBrimstone":      {SpellPower: 5},
	"titansCuirass":               {SpellPower: 10, Knowledge: -2},
	"armorOfWonder":               {Attack: 1, Defense: 1, SpellPower: 1, Knowledge: 1},
	"sandalsOfTheSaint":           {Attack: 2, Defense: 2, SpellPower: 2, Knowledge: 2},
	"celestialNecklaceOfBliss":    {Attack: 3, Defense: 3, SpellPower: 3, Knowledge: 3},
	"lionsShieldOfCourage":        {Attack: 4, Defense: 4, SpellPower: 4, Knowledge: 4},
	"swordOfJudgement":            {Attack: 5, Defense: 5, SpellPower: 5, Knowledge: 5},
	"helmOfHeavenlyEnlightenment": {Attack: 6, Defense: 6, SpellPower: 6, Knowledge: 6},
	"redDragonFlameTongue":        {Attack: 2, Defense: 2},
	"dragonScaleShield":           {Attack: 3, Defense: 3},
	"dragonScaleArmor":            {Attack: 4, Defense: 4},
	"dragonboneGreaves":           {SpellPower: 1, Knowledge: 1},
	"dragonWingTabard":            {SpellPower: 2, Knowledge: 2},
	"necklaceOfDragonteeth":       {SpellPower: 3, Knowledge: 3},
	"crownOfDragontooth":          {SpellPower: 4, Knowledge: 4},
	"vialOfDragonBlood":           {Attack: 5, Defense: 5},
	"armageddonsBlade":            {Attack: 3, Defense: 3, SpellPower: 3, Knowledge: 6},
	"powerOfTheDragonFather":      {Attack: 6, Defense: 6, SpellPower: 6, Knowledge: 6},
	"ringOfTheWayfarer":           {Speed: 1},
	"necklaceOfSwiftness":         {Speed: 1},
	"capeOfVelocity":              {Speed: 2},
}

// Hero is the scenario hero block.
type Hero struct {
	Attack     int               `json:"attack"`
	Defense    int               `json:"defense"`
	SpellPower int               `json:"spellpower"`
	Knowledge  int               `json:"knowledge"`
	Skills     map[string]string `json:"skills"`
	Artifacts  []Artifact        `json:"artifacts"`
	Luck       int               `json:"luck"`
	Morale     int               `json:"morale"`
	Offence    string            `json:"offence,omitempty"`
	Archery    string            `json:"archery,omitempty"`
	Armorer    string            `json:"armorer,omitempty"`
}

// UnmarshalJSON accepts the canonical hero object and the legacy flat form.
func (h *Hero) UnmarshalJSON(data []byte) error {
	type alias Hero
	var a alias
	if err := json.Unmarshal(data, &a); err != nil {
		return err
	}
	*h = Hero(a)
	for _, kv := range [][2]string{{"offence", h.Offence}, {"archery", h.Archery}, {"armorer", h.Armorer}} {
		if kv[1] != "" {
			if h.Skills == nil {
				h.Skills = map[string]string{}
			}
			if _, ok := h.Skills[kv[0]]; !ok {
				h.Skills[kv[0]] = kv[1]
			}
		}
	}
	return nil
}

// SkillLevel returns the hero's mastery for a secondary skill.
func (h *Hero) SkillLevel(name string) string {
	if h == nil || h.Skills == nil {
		return ""
	}
	return h.Skills[name]
}

// ValidateHero checks the skill names, mastery levels, slot count and artifact names.
func ValidateHero(h *Hero) error {
	if h == nil {
		return nil
	}
	if len(h.Skills) > 8 {
		return fmt.Errorf("hero carries %d secondary skills (at most 8 slots)", len(h.Skills))
	}
	known := map[string]bool{}
	for _, s := range SecondarySkills {
		known[s] = true
	}
	for name, lvl := range h.Skills {
		if !known[name] {
			return fmt.Errorf("hero skill %q is not a secondary skill", name)
		}
		ok := false
		for _, m := range MasteryLevels {
			if m == lvl {
				ok = true
			}
		}
		if !ok {
			return fmt.Errorf("hero skill %q has unknown mastery %q", name, lvl)
		}
	}
	for i, a := range h.Artifacts {
		if strings.TrimSpace(a.Name) == "" {
			return fmt.Errorf("hero artifact %d has no name", i)
		}
	}
	return nil
}

// HeroPrimaryTotals sums primary skills and speed with equipped artifacts.
func HeroPrimaryTotals(h *Hero) (attack, defense, spellpower, knowledge, speed int) {
	if h == nil {
		return
	}
	attack, defense, spellpower, knowledge = h.Attack, h.Defense, h.SpellPower, h.Knowledge
	for _, a := range h.Artifacts {
		if strings.HasPrefix(a.Slot, "BACKPACK") {
			continue
		}
		b, ok := ArtifactCatalog[a.Name]
		if !ok {
			continue
		}
		attack += b.Attack
		defense += b.Defense
		spellpower += b.SpellPower
		knowledge += b.Knowledge
		speed += b.Speed
	}
	return
}

// ApplyHeroBonuses adds hero primaries and the three damage skills.
func ApplyHeroBonuses(b *BonusBag, h *Hero) {
	if h == nil {
		return
	}
	attack, defense, _, _, speed := HeroPrimaryTotals(h)
	b.PrimaryAttack += attack
	b.PrimaryDefense += defense
	b.StacksSpeed += speed
	if v, ok := SkillPct["offence"][h.SkillLevel("offence")]; ok {
		b.PctDamageBoostMelee += v
	}
	if v, ok := SkillPct["archery"][h.SkillLevel("archery")]; ok {
		b.PctDamageBoostRanged += v
	}
	if v, ok := SkillPct["armorer"][h.SkillLevel("armorer")]; ok {
		b.GeneralDamageReductionAll += v
	}
}

// ApplySpells applies start-of-battle spell effects (VC spec §5.7).
func ApplySpells(b *BonusBag, spells map[string]string) {
	if len(spells) == 0 {
		return
	}
	if spells["haste"] != "" && spells["slow"] == "" {
		b.StacksSpeed += SpellBonus["haste"][spells["haste"]]
	} else if spells["slow"] != "" && spells["haste"] == "" {
		b.SlowPercent = SpellBonus["slow"][spells["slow"]]
	}
	if v := spells["bless"]; v != "" {
		b.AlwaysMaxDamage += SpellBonus["bless"][v]
		b.AlwaysMaxPresent = true
	}
	if v := spells["curse"]; v != "" {
		b.AlwaysMinDamage += SpellBonus["curse"][v]
		b.AlwaysMinPresent = true
	}
	if v := spells["shield"]; v != "" {
		b.GeneralDamageReductionMelee += SpellBonus["shield"][v]
	}
	if v := spells["airShield"]; v != "" {
		b.GeneralDamageReductionRanged += SpellBonus["airShield"][v]
	}
	if v := spells["slayer"]; v != "" {
		lvl := SpellBonus["slayer"][v]
		b.SlayerLevel = &lvl
	}
}
