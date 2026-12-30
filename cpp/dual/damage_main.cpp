// dual-compile driver for damage.cpp: pins the two VC spec 5.3 examples.
#include <cstdio>
#include "vcqb/damage.hpp"
int main() {
  using namespace vcqb;
  auto mk = [](const char* key, int atk, int def, int mn, int mx, int hp) {
    Creature* c = new Creature();
    c->key = key; c->name = key; c->attack = atk; c->defense = def; c->dmgMin = mn; c->dmgMax = mx; c->health = hp;
    return c;
  };
  Creature* pk = mk("pikeman", 4, 5, 1, 3, 10);
  Creature* hb = mk("halberdier", 6, 5, 2, 3, 10);
  Creature* an = mk("angel", 20, 20, 50, 50, 200);
  BonusBag b1, b2, b3, b4;
  Combatant a1 = newCombatant(*pk, 100, kSideA, &b1, 0);
  Combatant d1 = newCombatant(*pk, 100, kSideB, &b2, 1);
  a1.position = 86; d1.position = 100;
  Config cfg = defaultConfig();
  Range r1 = calculateDmgRange(newAttackInfo(&a1, &d1, 0, false, 86, 100), cfg);
  Combatant a2 = newCombatant(*hb, 100, kSideA, &b3, 0);
  Combatant d2 = newCombatant(*an, 10, kSideB, &b4, 1);
  a2.position = 86; d2.position = 100;
  Range r2 = calculateDmgRange(newAttackInfo(&a2, &d2, 0, false, 86, 100), cfg);
  SplitMix64 s1(424242), s2(424242);
  int v1 = actualDamage(&s1, r1, 100), v2 = actualDamage(&s1, r1, 100);
  int w1 = actualDamage(&s2, r1, 100), w2 = actualDamage(&s2, r1, 100);
  std::printf("pike=%d..%d avg=%d halberd=%d..%d avg=%d rand=%d,%d repro=%d\n", r1.min, r1.max,
              actualDamage(nullptr, r1, 100), r2.min, r2.max, actualDamage(nullptr, r2, 100), v1, v2,
              (v1 == w1 && v2 == w2) ? 1 : 0);
  std::printf("factors=%zu+%zu\n", defenseFactors(newAttackInfo(&a1, &d1, 0, false, 86, 100), cfg).size(),
              attackFactors(newAttackInfo(&a1, &d1, 0, false, 86, 100), cfg).size());
  return 0;
}
