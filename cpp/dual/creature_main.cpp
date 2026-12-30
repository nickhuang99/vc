// dual-compile driver for creature.cpp: loads the creature table, applies a
// hero + spells, prints the derived bonus facts.
#include <cstdio>
#include <fstream>
#include <sstream>
#include "vcqb/creature.hpp"
#ifndef VCQB_CREATURES_JSON
#define VCQB_CREATURES_JSON "internal/qb/creatures.json"
#endif
int main() {
  using namespace vcqb;
  std::ifstream in(VCQB_CREATURES_JSON);
  std::ostringstream ss;
  ss << in.rdbuf();
  Table t = parseTable(ss.str());
  std::string err;
  const Creature* pk = t.byNameOrId("pikeman", &err);
  const Creature* an = t.byNameOrId("13", &err);
  if (!pk || !an) { std::printf("lookup failed\n"); return 1; }
  BonusBag b = creatureBonuses(t, *pk);
  Hero h;
  h.attack = 10; h.defense = 9;
  h.skills["offence"] = "expert";
  h.artifacts.push_back({"swordOfJudgement", "RIGHT_HAND"});
  b = applyHeroBonuses(b, &h);
  b = applySpells(b, {{"shield", "advanced"}});
  std::printf("table=%d pikeman=%d/%d/%d-%d hp=%d angel=%s(%d) atk=%d def=%d melee=%d red=%d\n", t.len(), pk->attack,
              pk->defense, pk->dmgMin, pk->dmgMax, pk->health, an->key.c_str(), an->id, b.primaryAttack,
              b.primaryDefense, b.pctDamageBoostMelee, b.generalDamageReductionMelee);
  return 0;
}
