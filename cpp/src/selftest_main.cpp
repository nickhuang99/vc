// selftest_main.cpp — deterministic self-test for the clean-room C++ Quick
// Battle module (no external data files: pinned damage/formation cases).
#include <cstdio>
#include <string>
#include <vector>

#include "vcqb/battle.hpp"
#include "vcqb/json.hpp"
#include "vcqb/creature.hpp"
#include "vcqb/damage.hpp"
#include "vcqb/formation.hpp"
#include "vcqb/hex.hpp"

using namespace vcqb;

static int g_fails = 0;
static int g_checks = 0;

static void check(bool cond, const std::string& name) {
  g_checks++;
  if (!cond) {
    g_fails++;
    std::printf("FAIL %s\n", name.c_str());
  }
}

static Creature mkCreature(const std::string& key, int atk, int def, int dmin, int dmax, int hp) {
  Creature c;
  c.key = key;
  c.name = key;
  c.attack = atk;
  c.defense = def;
  c.dmgMin = dmin;
  c.dmgMax = dmax;
  c.health = hp;
  return c;
}

static void testFormula() {
  // factor names + order (11+11 contract)
  const std::vector<std::string> wantA = {"skill",       "offense_archery", "bless",        "luck",
                                           "jousting",    "from_back",       "death_blow",   "double_damage",
                                           "hate_creature", "hate_trait",    "revenge"};
  const std::vector<std::string> wantD = {"skill",       "armorer",       "magic_shield", "range_penalties",
                                           "obstacle",    "blind_paralysis", "unlucky",    "forgetfulness",
                                           "petrification", "magic",       "mind"};
  check(attackFactorNames() == wantA, "attack factor names/order");
  check(defenseFactorNames() == wantD, "defense factor names/order");

  // VC spec 5.3 example 1: pikeman(100) vs pikeman(100): attack 4 vs defense 5
  // -> defense skill 0.025 -> dmin=97 dmax=292 avg=194
  Creature pk = mkCreature("pikeman", 4, 5, 1, 3, 10);
  BonusBag ba, bb;
  Combatant a = newCombatant(pk, 100, kSideA, &ba, 0);
  Combatant b = newCombatant(pk, 100, kSideB, &bb, 1);
  a.position = 86;
  b.position = 100;
  AttackInfo info = newAttackInfo(&a, &b, 0, false, 86, 100);
  Config cfg = defaultConfig();
  Range r = calculateDmgRange(info, cfg);
  check(r.min == 97 && r.max == 292, "pike range 97..292 (got " + std::to_string(r.min) + ".." +
                                         std::to_string(r.max) + ")");
  check(actualDamage(nullptr, r, 100) == 194, "pike avg 194");

  // VC spec 5.3 example 2: halberdier(100) vs angel(10): 129..194 avg 161
  Creature hb = mkCreature("halberdier", 6, 5, 2, 3, 10);
  Creature an = mkCreature("angel", 20, 20, 50, 50, 200);
  BonusBag b2, b3;
  Combatant a2 = newCombatant(hb, 100, kSideA, &b2, 0);
  Combatant d2 = newCombatant(an, 10, kSideB, &b3, 1);
  a2.position = 86;
  d2.position = 100;
  AttackInfo info2 = newAttackInfo(&a2, &d2, 0, false, 86, 100);
  Range r2 = calculateDmgRange(info2, cfg);
  check(r2.min == 129 && r2.max == 194, "halberd range 129..194 (got " + std::to_string(r2.min) + ".." +
                                            std::to_string(r2.max) + ")");
  check(actualDamage(nullptr, r2, 100) == 161, "halberd avg 161");

  // random mode uses SplitMix64 n=min(10,qty) rolls and is reproducible
  SplitMix64 s1(424242), s2(424242);
  std::vector<int> v1, v2;
  for (int i = 0; i < 5; i++) {
    v1.push_back(actualDamage(&s1, r, 100));
    v2.push_back(actualDamage(&s2, r, 100));
  }
  check(v1 == v2, "splitmix64 reproducible");
  bool inRange = true;
  for (int v : v1) {
    if (v < r.min || v > r.max) inRange = false;
  }
  check(inRange, "random actual damage within range");
}

static void testFormation() {
  // 8-cell envelope: 2x4 grid, hero + 7 small = 8
  std::vector<std::vector<bool>> grid8 = {{true, true, true, true}, {true, true, true, true}};
  Formation f8 = newFormation(grid8, {1, 1, 1, 1, 1, 1, 1}, "col");
  check(f8.cells() == 8, "8-cell envelope");
  bool over7 = false;
  try {
    newFormation(grid8, {1, 1, 1, 1, 1, 1, 1, 1}, "col");
  } catch (const FormationError&) {
    over7 = true;
  }
  check(over7, "8 stacks (>7) refused");
  check(f8.hero.row == 0 && f8.hero.col == 0, "hero anchor (0,0)");
  check(f8.units[0].cells[0].row == 1 && f8.units[0].cells[0].col == 0, "unit0 head (1,0)");

  // 15-cell envelope: 3x5 grid, hero + 7 double-wide = 15
  std::vector<std::vector<bool>> grid15 = {
      {true, true, true, true, true}, {true, true, true, true, true}, {true, true, true, true, true}};
  Formation f15 = newFormation(grid15, {2, 2, 2, 2, 2, 2, 2}, "col");
  check(f15.cells() == 15, "15-cell envelope");

  // 14 cells available, 15 needed -> full error with code "full"
  std::vector<std::vector<bool>> grid14 = {
      {true, true, true, true, true}, {true, true, true, true, true}, {true, true, true, false, false}};
  bool full = false;
  try {
    newFormation(grid14, {2, 2, 2, 2, 2, 2, 2}, "col");
  } catch (const FormationError& e) {
    full = e.code == "full";
  }
  check(full, "14 cells for 15 needed refused (full)");

  // march order: col vs row
  std::vector<std::vector<bool>> grid23 = {{true, true, true}, {true, true, true}};
  Formation fcol = newFormation(grid23, {1, 1}, "col");
  Formation frow = newFormation(grid23, {1, 1}, "row");
  check(fcol.units[0].cells[0].row == 1 && fcol.units[0].cells[0].col == 0, "col fill order");
  check(frow.units[0].cells[0].row == 0 && frow.units[0].cells[0].col == 1, "row fill order");

  // double-wide footprints take 2 cells each, no reuse
  Formation fdw = newFormation(grid15, {2, 1, 2}, "col");
  check(fdw.units[0].cells.size() == 2 && fdw.units[1].cells.size() == 1 && fdw.units[2].cells.size() == 2 &&
            fdw.cells() == 1 + 2 + 1 + 2,
        "double-wide footprints");

  // swap: adjacent same-footprint allowed, non-adjacent refused, mismatch refused
  Formation fsw = newFormation(grid8, {1, 1, 1}, "col");
  FormationCell before0 = fsw.units[0].cells[0];
  FormationCell before2 = fsw.units[2].cells[0];
  check(!fsw.adjacent(0, 1), "diagonal units not adjacent");
  check(fsw.adjacent(0, 2), "u0/u2 adjacent");
  check(fsw.swap(0, 2).empty(), "adjacent swap allowed");
  check(fsw.units[0].cells[0] == before2 && fsw.units[2].cells[0] == before0, "swap exchanged cells");
  check(fsw.swap(2, 1) == "not_adjacent", "non-adjacent swap refused");
  Formation fmix = newFormation({{true, true}, {true, true}, {true, true}}, {2, 1}, "col");
  check(!fmix.swap(0, 1).empty(), "footprint-mismatched swap refused");

  // strategic cell -> battle hex mapping (17x11)
  bool ok = false;
  FormationCell cell{3, 0, true};
  int hA = battleHexFromStrategic(defaultField(), kSideA, cell, 0, "loose", {}, {}, true, &ok);
  check(ok && hA == 3 * kWidth + 1, "strategic A (3,0) -> 3*17+1");
  int hB = battleHexFromStrategic(defaultField(), kSideB, cell, 0, "loose", {}, {}, true, &ok);
  check(ok && hB == 3 * kWidth + (kWidth - 2), "strategic B (3,0) -> 3*17+15");
}


static void testSpecAndJson() {
  auto throwsSpec = [](const std::string& src) {
    try {
      Spec sp = parseSpec(src);
      Options o = specOptions(sp);
      (void)o;
      return false;
    } catch (const std::exception&) {
      return true;
    }
  };
  check(throwsSpec("{\"sideA\":[[0,1]],\"sideB\":[[0,1]],\"bogus\":1}"), "unknown scenario field refused");
  check(throwsSpec("{\"sideA\":[[0,1],[0,1],[0,1],[0,1],[0,1],[0,1],[0,1],[0,1]],\"sideB\":[[0,1]]}"),
        "8 stacks refused");
  check(throwsSpec("{\"sideA\":[],\"sideB\":[[0,1]]}"), "empty sideA refused");
  check(throwsSpec("{\"sideA\":[[0,1]],\"sideB\":[[0,1]],\"formationA\":\"wedge\"}"), "bad formation refused");
  check(throwsSpec("{\"sideA\":[[0,1]],\"sideB\":[[0,1]],\"seed\":-3}"), "negative seed refused");
  check(throwsSpec("{\"sideA\":[[0,1]],\"sideB\":[[0,1]],\"spellsA\":{\"fireball\":\"basic\"}}"),
        "unknown spell refused");
  check(!throwsSpec("{\"sideA\":[[0,1]],\"sideB\":[[0,1]],\"seed\":7}"), "valid scenario accepted");
  check(!throwsSpec("{\"side_a\":[[\"pikeman\",1]],\"side_b\":[[1,2]],\"max_rounds\":5}"),
        "snake_case aliases accepted");

  Json j = parseJson("{\"a\":[1,2,{\"b\":\"x\\u00e9\"}],\"c\":true}");
  check(j.isObject() && j.find("a") && j.find("a")->arr.size() == 3, "json nested array");
  check(j.find("c") && j.find("c")->isBool() && j.find("c")->asBool(), "json bool");
  check(j.find("a")->arr[2].find("b")->text == std::string("x\xc3\xa9"), "json \\u escape decoded to UTF-8");
}

int main() {
  testFormula();
  testFormation();
  testSpecAndJson();
  std::printf("selftest: %d checks, %d failed\n", g_checks, g_fails);
  return g_fails == 0 ? 0 : 1;
}
