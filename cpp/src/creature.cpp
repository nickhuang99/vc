// vcqb/creature.cpp — creature catalog, bonus bag, hero/spell tables.
#include "vcqb/creature.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>
#include <stdexcept>

#include "vcqb/json.hpp"

namespace vcqb {

namespace {

std::string lower(std::string s) {
  for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}
std::string stripChars(std::string s, const std::string& drop) {
  std::string out;
  for (char c : s) {
    if (drop.find(c) == std::string::npos) out.push_back(c);
  }
  return out;
}

int jInt(const Json& o, const char* key, int def = 0) {
  const Json* v = o.find(key);
  if (!v || v->isNull()) return def;
  if (v->isNumber()) return static_cast<int>(v->asInt());
  if (v->isBool()) return v->asBool() ? 1 : 0;
  return def;
}
bool jBool(const Json& o, const char* key) {
  const Json* v = o.find(key);
  if (!v || v->isNull()) return false;
  if (v->isBool()) return v->asBool();
  if (v->isNumber()) return v->asInt() != 0;
  return false;
}
std::string jStr(const Json& o, const char* key) {
  const Json* v = o.find(key);
  if (!v || v->isNull() || !v->isString()) return std::string();
  return v->text;
}

}  // namespace

const Creature* Table::findById(const std::string& id) const {
  auto it = byId.find(id);
  return it == byId.end() ? nullptr : &it->second;
}

const Creature* Table::byNameOrId(const std::string& key, std::string* err) const {
  if (const Creature* c = findById(key)) return c;
  std::string norm = lower(stripChars(stripChars(key, " "), "_"));
  for (const auto& id : order) {
    const Creature& c = byId.at(id);
    if (lower(c.key) == norm || lower(stripChars(c.name, " ")) == norm) return &c;
  }
  if (err) *err = "unknown creature: " + key;
  return nullptr;
}

Table parseTable(const std::string& src) {
  Json doc = parseJson(src);
  if (!doc.isObject()) throw std::runtime_error("creatures.json: top level is not an object");
  Table t;
  for (const auto& kv : doc.obj) {
    const Json& raw = kv.second;
    if (!raw.isObject()) throw std::runtime_error("creatures.json: entry " + kv.first + " is not an object");
    Creature c;
    c.id = jInt(raw, "id");
    c.key = jStr(raw, "key");
    c.name = jStr(raw, "name");
    c.faction = jStr(raw, "faction");
    c.level = jInt(raw, "level");
    c.attack = jInt(raw, "attack");
    c.defense = jInt(raw, "defense");
    c.dmgMin = jInt(raw, "dmg_min");
    c.dmgMax = jInt(raw, "dmg_max");
    c.health = jInt(raw, "health");
    c.speed = jInt(raw, "speed");
    c.shooter = jBool(raw, "shooter");
    c.shots = jInt(raw, "shots");
    c.flying = jBool(raw, "flying");
    c.doubleWide = jBool(raw, "double_wide");
    c.noMeleePenalty = jBool(raw, "no_melee_penalty");
    c.noDistancePenalty = jBool(raw, "no_distance_penalty");
    c.blocksRetaliation = jBool(raw, "blocks_retaliation");
    c.additionalRetaliation = jInt(raw, "additional_retaliation");
    c.additionalAttacks = jInt(raw, "additional_attacks");
    c.addAttacksMelee = jInt(raw, "add_attacks_melee");
    c.addAttacksRanged = jInt(raw, "add_attacks_ranged");
    c.unlimitedRetaliations = jBool(raw, "unlimited_retaliations");
    c.chargeImmunity = jBool(raw, "charge_immunity");
    c.enemyAttackReduction = jInt(raw, "enemy_attack_reduction");
    c.enemyDefenceReduction = jInt(raw, "enemy_defence_reduction");
    c.jousting = jInt(raw, "jousting");
    c.levelSpellImmunity = jInt(raw, "level_spell_immunity");
    c.mindImmunity = jBool(raw, "mind_immunity");
    c.aiValue = jInt(raw, "ai_value");
    c.rare = jBool(raw, "rare");
    if (const Json* hs = raw.find("hates")) {
      if (hs->isArray()) {
        for (const Json& h : hs->arr) {
          if (h.isString()) c.hates.push_back(h.text);
        }
      }
    }
    if (t.byId.count(kv.first)) throw std::runtime_error("creatures.json: duplicate id " + kv.first);
    t.byId.emplace(kv.first, c);
  }
  for (const auto& kv : t.byId) t.order.push_back(kv.first);
  std::sort(t.order.begin(), t.order.end());
  return t;
}

BonusBag creatureBonuses(const Table& t, const Creature& c) {
  BonusBag b;
  b.noMeleePenalty = c.noMeleePenalty;
  b.noDistancePenalty = c.noDistancePenalty;
  b.blocksRetaliation = c.blocksRetaliation;
  b.additionalRetaliation = c.additionalRetaliation;
  b.unlimitedRetaliations = c.unlimitedRetaliations;
  b.addAttacksMelee = c.addAttacksMelee;
  b.addAttacksRanged = c.addAttacksRanged;
  b.jousting = c.jousting;
  b.enemyDefenceReduction = c.enemyDefenceReduction;
  b.enemyAttackReduction = c.enemyAttackReduction;
  b.levelSpellImmunity = c.levelSpellImmunity;
  b.mindImmunity = c.mindImmunity;
  for (const std::string& raw : c.hates) {
    std::string norm = lower(stripChars(stripChars(raw, "_"), " "));
    for (const auto& id : t.order) {
      const Creature& o = t.byId.at(id);
      if (lower(o.key) == norm) b.hates[o.key] = 50;
    }
    b.hates[raw] = 50;
  }
  return b;
}

const std::map<std::string, ArtifactBonus>& artifactCatalog() {
  static const std::map<std::string, ArtifactBonus> cat = {
      {"centaurAxe", {2, 0, 0, 0, 0}},
      {"blackshardOfTheDeadKnight", {3, 0, 0, 0, 0}},
      {"greaterGnollsFlail", {4, 0, 0, 0, 0}},
      {"ogresClubOfHavoc", {5, 0, 0, 0, 0}},
      {"swordOfHellfire", {6, 0, 0, 0, 0}},
      {"titansGladius", {12, -3, 0, 0, 0}},
      {"shieldOfTheDwarvenLords", {0, 2, 0, 0, 0}},
      {"shieldOfTheYawningDead", {0, 3, 0, 0, 0}},
      {"bucklerOfTheGnollKing", {0, 4, 0, 0, 0}},
      {"targOfTheRampagingOgre", {0, 5, 0, 0, 0}},
      {"shieldOfTheDamned", {0, 6, 0, 0, 0}},
      {"sentinelsShield", {-3, 12, 0, 0, 0}},
      {"helmOfTheAlabasterUnicorn", {0, 0, 0, 1, 0}},
      {"skullHelmet", {0, 0, 0, 2, 0}},
      {"helmOfChaos", {0, 0, 0, 3, 0}},
      {"crownOfTheSupremeMagi", {0, 0, 0, 4, 0}},
      {"hellstormHelmet", {0, 0, 0, 5, 0}},
      {"thunderHelmet", {0, 0, -2, 10, 0}},
      {"breastplateOfPetrifiedWood", {0, 0, 1, 0, 0}},
      {"ribCage", {0, 0, 2, 0, 0}},
      {"scalesOfTheGreaterBasilisk", {0, 0, 3, 0, 0}},
      {"tunicOfTheCyclopsKing", {0, 0, 4, 0, 0}},
      {"breastplateOfBrimstone", {0, 0, 5, 0, 0}},
      {"titansCuirass", {0, 0, 10, -2, 0}},
      {"armorOfWonder", {1, 1, 1, 1, 0}},
      {"sandalsOfTheSaint", {2, 2, 2, 2, 0}},
      {"celestialNecklaceOfBliss", {3, 3, 3, 3, 0}},
      {"lionsShieldOfCourage", {4, 4, 4, 4, 0}},
      {"swordOfJudgement", {5, 5, 5, 5, 0}},
      {"helmOfHeavenlyEnlightenment", {6, 6, 6, 6, 0}},
      {"redDragonFlameTongue", {2, 2, 0, 0, 0}},
      {"dragonScaleShield", {3, 3, 0, 0, 0}},
      {"dragonScaleArmor", {4, 4, 0, 0, 0}},
      {"dragonboneGreaves", {0, 0, 1, 1, 0}},
      {"dragonWingTabard", {0, 0, 2, 2, 0}},
      {"necklaceOfDragonteeth", {0, 0, 3, 3, 0}},
      {"crownOfDragontooth", {0, 0, 4, 4, 0}},
      {"vialOfDragonBlood", {5, 5, 0, 0, 0}},
      {"armageddonsBlade", {3, 3, 3, 6, 0}},
      {"powerOfTheDragonFather", {6, 6, 6, 6, 0}},
      {"ringOfTheWayfarer", {0, 0, 0, 0, 1}},
      {"necklaceOfSwiftness", {0, 0, 0, 0, 1}},
      {"capeOfVelocity", {0, 0, 0, 0, 2}},
  };
  return cat;
}

const int* skillPct(const std::string& skill, const std::string& level) {
  static const std::map<std::string, std::map<std::string, int>> tbl = {
      {"offence", {{"basic", 10}, {"advanced", 20}, {"expert", 30}}},
      {"archery", {{"basic", 10}, {"advanced", 25}, {"expert", 50}}},
      {"armorer", {{"basic", 5}, {"advanced", 10}, {"expert", 15}}},
  };
  auto s = tbl.find(skill);
  if (s == tbl.end()) return nullptr;
  auto l = s->second.find(level);
  if (l == s->second.end()) return nullptr;
  return &l->second;
}

const int* spellBonus(const std::string& spell, const std::string& mastery) {
  static const std::map<std::string, std::map<std::string, int>> tbl = {
      {"haste", {{"basic", 3}, {"advanced", 5}, {"expert", 5}}},
      {"slow", {{"basic", 25}, {"advanced", 50}, {"expert", 50}}},
      {"bless", {{"basic", 0}, {"advanced", 1}, {"expert", 1}}},
      {"curse", {{"basic", 0}, {"advanced", 1}, {"expert", 1}}},
      {"shield", {{"basic", 30}, {"advanced", 30}, {"expert", 30}}},
      {"airShield", {{"basic", 30}, {"advanced", 30}, {"expert", 30}}},
      {"slayer", {{"basic", 1}, {"advanced", 2}, {"expert", 3}}},
  };
  auto s = tbl.find(spell);
  if (s == tbl.end()) return nullptr;
  auto l = s->second.find(mastery);
  if (l == s->second.end()) return nullptr;
  return &l->second;
}

const std::vector<std::string>& secondarySkills() {
  static const std::vector<std::string> v = {
      "pathfinding", "archery", "logistics", "scouting", "diplomacy", "navigation", "leadership", "wisdom",
      "mysticism", "luck", "ballistics", "eagleEye", "necromancy", "estates", "fireMagic", "airMagic",
      "waterMagic", "earthMagic", "scholar", "tactics", "artillery", "learning", "offence", "armorer",
      "intelligence", "sorcery", "resistance", "firstAid"};
  return v;
}

const std::vector<std::string>& masteryLevels() {
  static const std::vector<std::string> v = {"none", "basic", "advanced", "expert"};
  return v;
}

int spellManaCost(const std::string& spell) {
  if (spell == "haste") return 3;
  if (spell == "slow") return 3;
  if (spell == "bless") return 2;
  if (spell == "curse") return 2;
  if (spell == "shield") return 2;
  if (spell == "airShield") return 2;
  if (spell == "slayer") return 2;
  return 0;
}

BonusBag applyHeroBonuses(BonusBag b, const Hero* h) {
  if (!h) return b;
  int attack = h->attack, defense = h->defense, speed = 0;
  for (const auto& a : h->artifacts) {
    if (a.slot.rfind("BACKPACK", 0) == 0) continue;
    auto it = artifactCatalog().find(a.name);
    if (it == artifactCatalog().end()) continue;
    attack += it->second.attack;
    defense += it->second.defense;
    speed += it->second.speed;
  }
  b.primaryAttack += attack;
  b.primaryDefense += defense;
  b.stacksSpeed += speed;
  if (const int* v = skillPct("offence", h->skillLevel("offence"))) b.pctDamageBoostMelee += *v;
  if (const int* v = skillPct("archery", h->skillLevel("archery"))) b.pctDamageBoostRanged += *v;
  if (const int* v = skillPct("armorer", h->skillLevel("armorer"))) b.generalDamageReductionAll += *v;
  return b;
}

BonusBag applySpells(BonusBag b, const std::map<std::string, std::string>& spells) {
  if (spells.empty()) return b;
  auto get = [&](const char* k) -> std::string {
    auto it = spells.find(k);
    return it == spells.end() ? std::string() : it->second;
  };
  std::string haste = get("haste"), slow = get("slow");
  if (!haste.empty() && slow.empty()) {
    if (const int* v = spellBonus("haste", haste)) b.stacksSpeed += *v;
  } else if (!slow.empty() && haste.empty()) {
    if (const int* v = spellBonus("slow", slow)) b.slowPercent = *v;
  }
  if (std::string v = get("bless"); !v.empty()) {
    if (const int* x = spellBonus("bless", v)) b.alwaysMaxDamage += *x;
    b.alwaysMaxPresent = true;
  }
  if (std::string v = get("curse"); !v.empty()) {
    if (const int* x = spellBonus("curse", v)) b.alwaysMinDamage += *x;
    b.alwaysMinPresent = true;
  }
  if (std::string v = get("shield"); !v.empty()) {
    if (const int* x = spellBonus("shield", v)) b.generalDamageReductionMelee += *x;
  }
  if (std::string v = get("airShield"); !v.empty()) {
    if (const int* x = spellBonus("airShield", v)) b.generalDamageReductionRanged += *x;
  }
  if (std::string v = get("slayer"); !v.empty()) {
    if (const int* x = spellBonus("slayer", v)) b.slayerLevel = *x;
  }
  return b;
}

}  // namespace vcqb
