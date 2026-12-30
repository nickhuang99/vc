// dual-compile driver for battle.cpp: one full deterministic battle (pike).
#include <cstdio>
#include <fstream>
#include <sstream>
#include "vcqb/battle.hpp"
#ifndef VCQB_CREATURES_JSON
#define VCQB_CREATURES_JSON "internal/qb/creatures.json"
#endif
int main() {
  using namespace vcqb;
  std::ifstream in(VCQB_CREATURES_JSON);
  std::ostringstream ss;
  ss << in.rdbuf();
  auto table = std::make_shared<Table>(parseTable(ss.str()));
  Spec spec = parseSpec("{\"sideA\":[[0,100]],\"sideB\":[[0,100]]}");
  Options opts = specOptions(spec);
  std::string err;
  auto b = newBattle(opts, table, nullptr, &err);
  if (!b) { std::printf("battle error: %s\n", err.c_str()); return 1; }
  Result res = b->run();
  std::printf("%s/%d/%d+%d", res.winner.c_str(), res.rounds, res.aliveA, res.aliveB);
  for (const auto& s : res.stacksA) std::printf(" A%d:%d@%d", s.qty, s.hp, s.pos);
  for (const auto& s : res.stacksB) std::printf(" B%d:%d@%d", s.qty, s.hp, s.pos);
  std::printf("\n");
  return 0;
}
