// dual_compile_driver.cpp — compiled by /home/nick/opt/ftlc/dual-compile.sh
// for the ledger. This file deliberately uses C++ STL/std features across
// C++17/20/23 so the ftlc verifier is exercised on real VC code shapes
// (std::optional, std::map, lambdas, std::algorithm, string formatting).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <vector>

#include "vcqb/battle.hpp"
#include "vcqb/creature.hpp"
#include "vcqb/damage.hpp"
#include "vcqb/hex.hpp"

#ifndef VCQB_CREATURES_JSON
#define VCQB_CREATURES_JSON "internal/qb/creatures.json"
#endif

int main() {
  using namespace vcqb;
  std::optional<int> cap = 10;
  if (!cap) return 1;
  std::printf("c++=%ld opt=%d\n", static_cast<long>(__cplusplus), *cap);

  // a tiny in-memory creature + formula evaluation (no file I/O needed)
  Creature pk;
  pk.key = "pikeman";
  pk.name = "Pikeman";
  pk.attack = 4;
  pk.defense = 5;
  pk.dmgMin = 1;
  pk.dmgMax = 3;
  pk.health = 10;
  BonusBag b1, b2;
  Combatant a = newCombatant(pk, 100, kSideA, &b1, 0);
  Combatant d = newCombatant(pk, 100, kSideB, &b2, 1);
  a.position = 86;
  d.position = 100;
  Config cfg = defaultConfig();
  Range r = calculateDmgRange(newAttackInfo(&a, &d, 0, false, 86, 100), cfg);
  int avg = actualDamage(nullptr, r, 100);
  const Field& f = defaultField();
  std::vector<int> pos = f.placeStacks("attacker", 2, "loose", {}, {true, false}, true);
  std::string out = "range=" + std::to_string(r.min) + ".." + std::to_string(r.max) + " avg=" + std::to_string(avg);
  std::vector<int> sorted = pos;
  std::sort(sorted.begin(), sorted.end());
  for (int p : sorted) out += " " + std::to_string(p);
  std::printf("%s\n", out.c_str());
  std::printf("sqrt=%.6f floor=%.6f\n", std::sqrt(2.0), std::floor(3.999999));
  return 0;
}
