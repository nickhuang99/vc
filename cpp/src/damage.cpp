// vcqb/damage.cpp — the 11+11 factor damage formula.
#include "vcqb/damage.hpp"

#include <algorithm>
#include <cmath>

namespace vcqb {

std::vector<int> Combatant::hexes(int pos) const { return fieldRef().unitHexes(pos, doubleWide(), side); }

Combatant newCombatant(const Creature& c, int count, Side side, BonusBag* b, int unitID) {
  Combatant cb;
  cb.creature = &c;
  int mh = c.health + (b ? b->stackHealth : 0);
  if (mh < 1) mh = 1;
  cb.maxHealth = mh;
  cb.baseCount = count;
  cb.side = side;
  cb.bonuses = b;
  cb.unitID = unitID;
  cb.position = kInvalid;
  cb.field = nullptr;
  cb.totalHP = mh * count;
  cb.retaliationsLeft = cb.retaliationsTotal();
  return cb;
}

AttackInfo newAttackInfo(Combatant* a, Combatant* d, int charge, bool shooting, int attackerPos, int defenderPos) {
  AttackInfo i;
  i.attacker = a;
  i.defender = d;
  i.chargeDistance = charge;
  i.shooting = shooting;
  i.attackerPos = attackerPos;
  i.defenderPos = defenderPos;
  const Field* f = a->field;
  if (!f) f = &defaultField();
  i.field = f;
  i.attackerQty = a->count();
  return i;
}

AttackInfo AttackInfo::reversed() const {
  AttackInfo r = *this;
  r.attacker = defender;
  r.defender = attacker;
  r.attackerPos = defenderPos;
  r.defenderPos = attackerPos;
  r.attackerQty = defender->count();
  return r;
}

const std::vector<std::string>& attackFactorNames() {
  static const std::vector<std::string> v = {"skill", "offense_archery", "bless", "luck", "jousting",
                                              "from_back", "death_blow", "double_damage", "hate_creature",
                                              "hate_trait", "revenge"};
  return v;
}

const std::vector<std::string>& defenseFactorNames() {
  static const std::vector<std::string> v = {"skill", "armorer", "magic_shield", "range_penalties", "obstacle",
                                              "blind_paralysis", "unlucky", "forgetfulness", "petrification",
                                              "magic", "mind"};
  return v;
}

static int maxInt(int a, int b) { return a > b ? a : b; }

int baseDamageSingleMin(const AttackInfo& i) {
  int mn = i.attacker->minDamage(), mx = i.attacker->maxDamage();
  if (mn > mx) std::swap(mn, mx);
  return mn;
}
int baseDamageSingleMax(const AttackInfo& i) {
  int mn = i.attacker->minDamage(), mx = i.attacker->maxDamage();
  if (mn > mx) std::swap(mn, mx);
  return mx;
}

void baseDamageBlessCurse(const AttackInfo& i, int& mn, int& mx) {
  const BonusBag& b = *i.attacker->bonuses;
  int curseVal = b.alwaysMinDamage, blessVal = b.alwaysMaxDamage;
  bool cursePresent = b.alwaysMinPresent || curseVal != 0;
  bool blessPresent = b.alwaysMaxPresent || blessVal != 0;
  int additive = blessVal - curseVal;
  int bmn = baseDamageSingleMin(i), bmx = baseDamageSingleMax(i);
  int modMn = maxInt(1, bmn + additive);
  int modMx = maxInt(1, bmx + additive);
  if (cursePresent && blessPresent) {
    mn = modMn;
    mx = modMx;
    return;
  }
  if (cursePresent) {
    mn = modMn;
    mx = modMn;
    return;
  }
  if (blessPresent) {
    mn = modMx;
    mx = modMx;
    return;
  }
  mn = modMn;
  mx = modMx;
}

void baseDamageStack(const AttackInfo& i, int& mn, int& mx) {
  int count = i.attacker->count();
  baseDamageBlessCurse(i, mn, mx);
  mn *= count;
  mx *= count;
}

int actorAttackBase(const AttackInfo& i) { return i.attacker->attack(); }

int actorAttackIgnored(const AttackInfo& i) {
  int pct = i.defender->bonuses->enemyAttackReduction;
  if (pct > 0) {
    int base = actorAttackBase(i);
    int red = (base * pct) / 100;
    if (red > base) red = base;
    return -red;
  }
  return 0;
}

int actorAttackSlayer(const AttackInfo& i) {
  if (i.defender->bonuses->king == 0 || !i.attacker->bonuses->slayerLevel) return 0;
  return 0;  // SlayerLevelPower is 0 for every mastery level in the base model
}

int actorAttackEffective(const AttackInfo& i) {
  return actorAttackBase(i) + actorAttackSlayer(i) + actorAttackIgnored(i);
}

int targetDefenseBase(const AttackInfo& i) { return i.defender->defense(); }

int targetDefenseIgnored(const AttackInfo& i) {
  double pct = static_cast<double>(i.attacker->bonuses->enemyDefenceReduction) / 100.0;
  if (pct > 0) {
    int base = targetDefenseBase(i);
    int red = static_cast<int>(std::floor(pct * static_cast<double>(base))) + 1;
    if (red > base) red = base;
    return -red;
  }
  return 0;
}

int targetDefenseEffective(const AttackInfo& i) { return targetDefenseBase(i) + targetDefenseIgnored(i); }

double attackSkillFactor(const AttackInfo& i, const Config& cfg) {
  int adv = actorAttackEffective(i) - targetDefenseEffective(i);
  if (adv > 0) return std::min(cfg.attackFactor * static_cast<double>(adv), cfg.attackCap);
  return 0;
}

double attackBlessFactor(const AttackInfo& i) {
  return static_cast<double>(i.attacker->bonuses->generalDamagePremy) / 100.0;
}

double attackOffenseArcheryFactor(const AttackInfo& i) {
  if (i.shooting) return static_cast<double>(i.attacker->bonuses->pctDamageBoostRanged) / 100.0;
  return static_cast<double>(i.attacker->bonuses->pctDamageBoostMelee) / 100.0;
}

double attackLuckFactor(const AttackInfo& i) { return i.lucky ? 1.0 : 0.0; }

double attackDeathBlowFactor(const AttackInfo& i) { return i.deathBlow ? 1.0 : 0.0; }

double attackDoubleDamageFactor(const AttackInfo& i) {
  if (i.doubleDamage) return static_cast<double>(i.attacker->bonuses->bonusDamagePercentage) / 100.0;
  return 0;
}

double attackJoustingFactor(const AttackInfo& i) {
  if (i.chargeDistance > 0 && i.attacker->bonuses->jousting != 0 && !i.defender->creature->chargeImmunity) {
    return static_cast<double>(i.chargeDistance * i.attacker->bonuses->jousting) / 100.0;
  }
  return 0;
}

double attackFromBackFactor(const AttackInfo& i) {
  int v = i.defender->bonuses->vulnerableFromBack;
  if (v == 0) return 0;
  int ap = i.attackerPos, dp = i.defenderPos;
  if (ap == kInvalid) ap = i.attacker->position;
  if (dp == kInvalid) dp = i.defender->position;
  if (i.fieldRef().isToReverse(ap, i.attacker->side, dp, i.defender->doubleWide(), i.attacker->doubleWide(),
                               i.defender->side)) {
    return static_cast<double>(v) / 100.0;
  }
  return 0;
}

double attackHateCreatureFactor(const AttackInfo& i) {
  auto it = i.attacker->bonuses->hates.find(i.defender->creature->key);
  if (it != i.attacker->bonuses->hates.end()) return static_cast<double>(it->second) / 100.0;
  return 0;
}

double attackHateTraitFactor(const AttackInfo& i) {
  int total = 0;
  for (const auto& kv : i.attacker->bonuses->hatesTraits) {
    if (kv.first == "mind_immunity" || kv.first == "MindImmunity") {
      if (i.defender->bonuses->mindImmunity) total += kv.second;
    }
  }
  return static_cast<double>(total) / 100.0;
}

double attackRevengeFactor(const AttackInfo& i) {
  if (i.attacker->bonuses->revenge) {
    double inner = static_cast<double>((i.attacker->baseCount + 1) * i.attacker->maxHealth) /
                       static_cast<double>(i.attacker->availableHealth() + i.attacker->maxHealth) -
                   1.0;
    if (inner > 0) return std::sqrt(inner);
  }
  return 0;
}

double defenseSkillFactor(const AttackInfo& i, const Config& cfg) {
  int adv = targetDefenseEffective(i) - actorAttackEffective(i);
  if (adv > 0) return std::min(cfg.defenseFactor * static_cast<double>(adv), cfg.defenseCap);
  return 0;
}

double defenseArmorerFactor(const AttackInfo& i) {
  return static_cast<double>(i.defender->bonuses->generalDamageReductionAll) / 100.0;
}

double defenseMagicShieldFactor(const AttackInfo& i) {
  const BonusBag& b = *i.defender->bonuses;
  if (i.shooting) return static_cast<double>(b.generalDamageReductionRanged) / 100.0;
  return static_cast<double>(b.generalDamageReductionMelee) / 100.0;
}

bool battleHasDistancePenalty(const Combatant& attacker, const Combatant* defender, int attackerPos, int defenderPos,
                              const Field* field) {
  const Field& f = field ? *field : defaultField();
  const BonusBag& b = *attacker.bonuses;
  if (b.noDistancePenalty) return false;
  if (attackerPos == kInvalid) attackerPos = attacker.position;
  if (defenderPos == kInvalid) defenderPos = defender->position;
  if (defender != nullptr) {
    int rng = kShootingPenaltyDist;
    if (b.limitedShootingRange) rng = *b.limitedShootingRange;
    for (int h : defender->hexes(defenderPos)) {
      if (f.distance(attackerPos, h) <= rng) return false;
    }
    return true;
  }
  return f.distance(attackerPos, defenderPos) > kShootingPenaltyDist;
}

double defenseRangePenaltiesFactor(const AttackInfo& i) {
  if (i.shooting) {
    int ap = i.attackerPos, dp = i.defenderPos;
    if (ap == kInvalid) ap = i.attacker->position;
    if (dp == kInvalid) dp = i.defender->position;
    if (battleHasDistancePenalty(*i.attacker, i.defender, ap, dp, i.field) ||
        i.defender->bonuses->flagAdvancedAirShield) {
      return 0.5;
    }
    return 0;
  }
  if (i.attacker->isShooter() && !i.attacker->bonuses->noMeleePenalty) return 0.5;
  return 0;
}

double defenseObstacleFactor(const AttackInfo&) { return 0; }

double defenseUnluckyFactor(const AttackInfo& i) { return i.unlucky ? 0.5 : 0.0; }

double defenseBlindParalysisFactor(const AttackInfo& i) {
  return static_cast<double>(i.attacker->bonuses->blindParalysis) / 100.0;
}

double defenseForgetfulnessFactor(const AttackInfo& i) {
  if (i.shooting) {
    if (i.attacker->bonuses->forgetful && (*i.attacker->bonuses->forgetful == 0 || *i.attacker->bonuses->forgetful == 1)) {
      return 0.5;
    }
  }
  return 0;
}

double defensePetrificationFactor(const AttackInfo& i) {
  return static_cast<double>(i.defender->bonuses->generalDamageReductionSpell) / 100.0;
}

double defenseMagicFactor(const AttackInfo& i) {
  if (i.attacker->creature->key == "magicElemental" && i.defender->bonuses->levelSpellImmunity >= 5) return 0.5;
  return 0;
}

double defenseMindFactor(const AttackInfo& i) {
  if (i.attacker->creature->key == "psychicElemental" && i.defender->bonuses->mindImmunity) return 0.5;
  return 0;
}

std::vector<double> attackFactors(const AttackInfo& i, const Config& cfg) {
  return {attackSkillFactor(i, cfg),     attackOffenseArcheryFactor(i), attackBlessFactor(i),
          attackLuckFactor(i),           attackJoustingFactor(i),       attackFromBackFactor(i),
          attackDeathBlowFactor(i),      attackDoubleDamageFactor(i),   attackHateCreatureFactor(i),
          attackHateTraitFactor(i),      attackRevengeFactor(i)};
}

std::vector<double> defenseFactors(const AttackInfo& i, const Config& cfg) {
  return {defenseSkillFactor(i, cfg),        defenseArmorerFactor(i),       defenseMagicShieldFactor(i),
          defenseRangePenaltiesFactor(i),    defenseObstacleFactor(i),      defenseBlindParalysisFactor(i),
          defenseUnluckyFactor(i),           defenseForgetfulnessFactor(i), defensePetrificationFactor(i),
          defenseMagicFactor(i),             defenseMindFactor(i)};
}

bool damageCap(const AttackInfo& i, int& cap) {
  int pct = i.defender->bonuses->damageReceivedCap;
  if (pct <= 0) return false;
  cap = i.defender->maxHealth * pct / 100;
  return true;
}

int casualties(int damageDealt, const Combatant& defender) {
  if (damageDealt < defender.firstHPLeft()) return 0;
  int k = 1 + (damageDealt - defender.firstHPLeft()) / defender.maxHealth;
  int c = defender.count();
  if (k > c) k = c;
  return k;
}

Range calculateDmgRange(const AttackInfo& i, const Config& cfg) {
  int baseMin = 0, baseMax = 0;
  baseDamageStack(i, baseMin, baseMax);
  double attackTotal = 1.0;
  for (double f : attackFactors(i, cfg)) attackTotal += f;
  double defenseTotal = 1.0;
  for (double f : defenseFactors(i, cfg)) defenseTotal *= 1 - std::min(1.0, f);
  double resulting = attackTotal * defenseTotal;
  Range r;
  r.min = maxInt(1, static_cast<int>(std::floor(static_cast<double>(baseMin) * resulting)));
  r.max = maxInt(1, static_cast<int>(std::floor(static_cast<double>(baseMax) * resulting)));
  int cap = 0;
  if (damageCap(i, cap)) {
    if (r.min > cap) r.min = cap;
    if (r.max > cap) r.max = cap;
  }
  r.killsMin = casualties(r.min, *i.defender);
  r.killsMax = casualties(r.max, *i.defender);
  return r;
}

int averageDamage(const AttackInfo& i, const Config& cfg) {
  Range r = calculateDmgRange(i, cfg);
  return actualDamage(nullptr, r, i.attacker->count());
}

int actualDamage(Roller* rng, const Range& r, int attackerQty) {
  if (rng == nullptr) {
    int d = (r.min + r.max) / 2;
    if (d < 1) d = 1;
    return d;
  }
  if (r.max <= r.min) return r.min;
  int n = attackerQty;
  if (n > 10) n = 10;
  if (n < 1) n = 1;
  int sum = 0;
  for (int k = 0; k < n; k++) sum += rng->intInclusive(r.min, r.max);
  return sum / n;
}

}  // namespace vcqb
