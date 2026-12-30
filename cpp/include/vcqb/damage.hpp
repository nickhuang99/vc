// vcqb/damage.hpp — the 11+11 attack/defense factor damage formula
// (clean-room port of the VC Go internal/qb damage model).
#ifndef VCQB_DAMAGE_HPP
#define VCQB_DAMAGE_HPP

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "vcqb/creature.hpp"
#include "vcqb/hex.hpp"

namespace vcqb {

constexpr double kAttackFactor = 0.05;
constexpr double kAttackFactorCap = 4.0;
constexpr double kDefenseFactor = 0.025;
constexpr double kDefenseFactorCap = 0.70;
constexpr int kShootingPenaltyDist = 10;

struct Config {
  double attackFactor = kAttackFactor;
  double attackCap = kAttackFactorCap;
  double defenseFactor = kDefenseFactor;
  double defenseCap = kDefenseFactorCap;
  const Field* field = nullptr;
  const Field& fieldRef() const { return field ? *field : defaultField(); }
};
inline Config defaultConfig() { return Config(); }

// Roller is the random source interface (nullptr = deterministic mode).
struct Roller {
  virtual ~Roller() = default;
  virtual int intInclusive(int lo, int hi) = 0;
};

// SplitMix64 is the deterministic 64-bit PRNG (seed != 0 random mode).
struct SplitMix64 : Roller {
  uint64_t state;
  explicit SplitMix64(uint64_t seed) : state(seed) {}
  uint64_t next() {
    state += 0x9e3779b97f4a7c15ULL;
    uint64_t z = state;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
  }
  int intInclusive(int lo, int hi) override {
    if (hi <= lo) return lo;
    uint64_t span = static_cast<uint64_t>(hi - lo) + 1;
    uint64_t thresh = (~static_cast<uint64_t>(0) / span) * span;
    for (;;) {
      uint64_t v = next();
      if (v < thresh) return lo + static_cast<int>(v % span);
    }
  }
};

struct Combatant {
  const Creature* creature = nullptr;
  int maxHealth = 0;
  int totalHP = 0;
  int baseCount = 0;
  Side side = kSideA;
  BonusBag* bonuses = nullptr;
  int unitID = 0;
  int position = kInvalid;
  int retaliationsLeft = 0;
  const Field* field = nullptr;
  bool defending = false;
  bool waited = false;

  int count() const {
    if (totalHP <= 0) return 0;
    return (totalHP + maxHealth - 1) / maxHealth;
  }
  int firstHPLeft() const {
    if (totalHP <= 0) return 0;
    int rem = totalHP % maxHealth;
    if (rem != 0) return rem;
    return maxHealth;
  }
  bool alive() const { return totalHP > 0; }
  int availableHealth() const {
    if (totalHP < 0) return 0;
    return totalHP;
  }
  int damage(int amount) {
    if (amount <= 0) return 0;
    int applied = amount;
    if (applied > totalHP) applied = totalHP;
    totalHP -= applied;
    return applied;
  }
  int attack() const {
    int a = creature->attack + bonuses->primaryAttack;
    return a < 0 ? 0 : a;
  }
  int defense() const {
    int d = creature->defense + bonuses->primaryDefense;
    return d < 0 ? 0 : d;
  }
  int minDamage() const { return creature->dmgMin; }
  int maxDamage() const { return creature->dmgMax; }
  bool isShooter() const { return bonuses->shots > 0 || creature->shooter; }
  bool canShoot() const {
    int total = creature->shots + bonuses->shots;
    if (total <= 0 || total - bonuses->shotsUsed < 1) return false;
    if (bonuses->forgetful && *bonuses->forgetful > 1) return false;
    return true;
  }
  int retaliationsTotal() const {
    if (bonuses->noRetaliation) return 0;
    if (bonuses->unlimitedRetaliations) return -1;
    return 1 + bonuses->additionalRetaliation;
  }
  bool ableToRetaliate() const {
    if (!alive()) return false;
    int t = retaliationsTotal();
    if (t == 0) return false;
    if (t < 0) return true;
    return retaliationsLeft > 0;
  }
  void useRetaliation() {
    if (retaliationsLeft > 0) retaliationsLeft--;
  }
  void resetRound() {
    retaliationsLeft = retaliationsTotal();
    waited = false;
    defending = false;
  }
  int speed() const {
    int s = creature->speed + bonuses->stacksSpeed;
    return s < 0 ? 0 : s;
  }
  int totalAttacks(bool ranged) const {
    int extra = ranged ? bonuses->addAttacksRanged : bonuses->addAttacksMelee;
    return 1 + extra;
  }
  bool doubleWide() const { return creature->doubleWide; }
  std::vector<int> hexes(int pos) const;
  const Field& fieldRef() const { return field ? *field : defaultField(); }
};

Combatant newCombatant(const Creature& c, int count, Side side, BonusBag* b, int unitID);

struct AttackInfo {
  Combatant* attacker = nullptr;
  Combatant* defender = nullptr;
  int chargeDistance = 0;
  bool shooting = false;
  bool lucky = false;
  bool unlucky = false;
  bool deathBlow = false;
  bool doubleDamage = false;
  int attackerPos = kInvalid;
  int defenderPos = kInvalid;
  const Field* field = nullptr;
  int attackerQty = 0;

  const Field& fieldRef() const { return field ? *field : defaultField(); }
  AttackInfo reversed() const;
};

AttackInfo newAttackInfo(Combatant* a, Combatant* d, int charge, bool shooting, int attackerPos, int defenderPos);

// The 11 attack factors + 11 defense factors (ORDER IS THE CONTRACT).
const std::vector<std::string>& attackFactorNames();
const std::vector<std::string>& defenseFactorNames();

int baseDamageSingleMin(const AttackInfo& i);
int baseDamageSingleMax(const AttackInfo& i);
void baseDamageBlessCurse(const AttackInfo& i, int& mn, int& mx);
void baseDamageStack(const AttackInfo& i, int& mn, int& mx);

int actorAttackBase(const AttackInfo& i);
int actorAttackIgnored(const AttackInfo& i);
int actorAttackSlayer(const AttackInfo& i);
int actorAttackEffective(const AttackInfo& i);
int targetDefenseBase(const AttackInfo& i);
int targetDefenseIgnored(const AttackInfo& i);
int targetDefenseEffective(const AttackInfo& i);

double attackSkillFactor(const AttackInfo& i, const Config& cfg);
double attackOffenseArcheryFactor(const AttackInfo& i);
double attackBlessFactor(const AttackInfo& i);
double attackLuckFactor(const AttackInfo& i);
double attackJoustingFactor(const AttackInfo& i);
double attackFromBackFactor(const AttackInfo& i);
double attackDeathBlowFactor(const AttackInfo& i);
double attackDoubleDamageFactor(const AttackInfo& i);
double attackHateCreatureFactor(const AttackInfo& i);
double attackHateTraitFactor(const AttackInfo& i);
double attackRevengeFactor(const AttackInfo& i);

double defenseSkillFactor(const AttackInfo& i, const Config& cfg);
double defenseArmorerFactor(const AttackInfo& i);
double defenseMagicShieldFactor(const AttackInfo& i);
bool battleHasDistancePenalty(const Combatant& attacker, const Combatant* defender, int attackerPos, int defenderPos,
                              const Field* field);
double defenseRangePenaltiesFactor(const AttackInfo& i);
double defenseObstacleFactor(const AttackInfo& i);
double defenseUnluckyFactor(const AttackInfo& i);
double defenseBlindParalysisFactor(const AttackInfo& i);
double defenseForgetfulnessFactor(const AttackInfo& i);
double defensePetrificationFactor(const AttackInfo& i);
double defenseMagicFactor(const AttackInfo& i);
double defenseMindFactor(const AttackInfo& i);

std::vector<double> attackFactors(const AttackInfo& i, const Config& cfg);
std::vector<double> defenseFactors(const AttackInfo& i, const Config& cfg);

bool damageCap(const AttackInfo& i, int& cap);
int casualties(int damageDealt, const Combatant& defender);

struct Range {
  int min = 0, max = 0, killsMin = 0, killsMax = 0;
};

Range calculateDmgRange(const AttackInfo& i, const Config& cfg);
int averageDamage(const AttackInfo& i, const Config& cfg);
int actualDamage(Roller* rng, const Range& r, int attackerQty);

}  // namespace vcqb

#endif  // VCQB_DAMAGE_HPP
