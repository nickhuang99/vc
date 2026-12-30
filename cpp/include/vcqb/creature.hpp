// vcqb/creature.hpp — creature catalog, bonus bag, hero/spell bonuses
// (clean-room port of the VC Go internal/qb creature model).
#ifndef VCQB_CREATURE_HPP
#define VCQB_CREATURE_HPP

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace vcqb {

struct Creature {
  int id = 0;
  std::string key, name, faction;
  int level = 0;
  int attack = 0, defense = 0;
  int dmgMin = 0, dmgMax = 0;
  int health = 0, speed = 0;
  bool shooter = false;
  int shots = 0;
  bool flying = false;
  bool doubleWide = false;
  bool noMeleePenalty = false;
  bool noDistancePenalty = false;
  bool blocksRetaliation = false;
  int additionalRetaliation = 0;
  int additionalAttacks = 0;
  int addAttacksMelee = 0;
  int addAttacksRanged = 0;
  bool unlimitedRetaliations = false;
  bool chargeImmunity = false;
  int enemyAttackReduction = 0;
  int enemyDefenceReduction = 0;
  int jousting = 0;
  int levelSpellImmunity = 0;
  bool mindImmunity = false;
  int aiValue = 0;
  bool rare = false;
  std::vector<std::string> hates;
};

struct Table {
  std::map<std::string, Creature> byId;
  std::vector<std::string> order;  // sorted id keys like Go's sort.Strings
  int len() const { return static_cast<int>(byId.size()); }
  const Creature* findById(const std::string& id) const;
  // byNameOrID resolves a numeric id, exact id, or normalized key/name.
  const Creature* byNameOrId(const std::string& key, std::string* err) const;
};

// parseTable decodes a creatures.json blob (map id -> creature object).
Table parseTable(const std::string& json);

struct BonusBag {
  int alwaysMinDamage = 0;
  int alwaysMaxDamage = 0;
  bool alwaysMinPresent = false;
  bool alwaysMaxPresent = false;
  int enemyAttackReduction = 0;
  std::optional<int> slayerLevel;
  int enemyDefenceReduction = 0;
  int generalDamagePremy = 0;
  int pctDamageBoostMelee = 0;
  int pctDamageBoostRanged = 0;
  int bonusDamagePercentage = 0;
  int jousting = 0;
  int vulnerableFromBack = 0;
  std::map<std::string, int> hates;
  std::map<std::string, int> hatesTraits;
  bool revenge = false;
  int generalDamageReductionAll = 0;
  int generalDamageReductionMelee = 0;
  int generalDamageReductionRanged = 0;
  int generalDamageReductionSpell = 0;
  bool noMeleePenalty = false;
  bool noDistancePenalty = false;
  std::optional<int> limitedShootingRange;
  int blindParalysis = 0;
  std::optional<int> forgetful;
  int levelSpellImmunity = 0;
  bool mindImmunity = false;
  int damageReceivedCap = 0;
  bool blocksRetaliation = false;
  bool noRetaliation = false;
  int additionalRetaliation = 0;
  bool unlimitedRetaliations = false;
  int addAttacksMelee = 0;
  int addAttacksRanged = 0;
  int primaryAttack = 0;
  int primaryDefense = 0;
  int stackHealth = 0;
  int stacksSpeed = 0;
  int shots = 0;
  int shotsUsed = 0;
  int slowPercent = 0;
  int king = 0;
  bool flagAdvancedAirShield = false;
};

BonusBag creatureBonuses(const Table& t, const Creature& c);
BonusBag applyHeroBonuses(BonusBag b, const struct Hero* h);
BonusBag applySpells(BonusBag b, const std::map<std::string, std::string>& spells);

// Hero is the scenario hero block.
struct Hero {
  int attack = 0, defense = 0, spellpower = 0, knowledge = 0;
  std::map<std::string, std::string> skills;
  int luck = 0, morale = 0;
  struct Artifact {
    std::string name, slot;
  };
  std::vector<Artifact> artifacts;
  std::string skillLevel(const std::string& n) const {
    auto it = skills.find(n);
    return it == skills.end() ? std::string() : it->second;
  }
};

struct ArtifactBonus {
  int attack = 0, defense = 0, spellPower = 0, knowledge = 0, speed = 0;
};

const std::map<std::string, ArtifactBonus>& artifactCatalog();

// skillPct(spell) lookup: returns pointer to value or nullptr.
const int* skillPct(const std::string& skill, const std::string& level);
const int* spellBonus(const std::string& spell, const std::string& mastery);
const std::vector<std::string>& secondarySkills();
const std::vector<std::string>& masteryLevels();
int spellManaCost(const std::string& spell);

}  // namespace vcqb

#endif  // VCQB_CREATURE_HPP
