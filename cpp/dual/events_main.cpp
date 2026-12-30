// dual-compile driver for the event stream: runs inline scenarios and prints
// an FNV-1a hash over the full JSONL event stream (gcc vs ftlc must agree).
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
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
  const char* cases[] = {
      "{\"sideA\":[[0,100]],\"sideB\":[[0,100]]}",
      "{\"sideA\":[[2,40],[0,10]],\"sideB\":[[1,40],[0,10]],\"max_rounds\":6,\"trace\":true}",
      "{\"sideA\":[[0,100]],\"sideB\":[[0,100]],\"max_rounds\":1,\"trace\":true}",
      "{\"sideA\":[[0,30]],\"sideB\":[[0,30]],\"heroA\":{\"knowledge\":5},\"casts_per_round\":1,"
      "\"cast_rules\":[{\"Side\":0,\"Round\":1,\"Spell\":\"bless\",\"Mastery\":\"expert\",\"Target\":-1}]}",
  };
  for (const char* src : cases) {
    Options opts = specOptions(parseSpec(src));
    std::string err;
    auto b = newBattle(opts, table, nullptr, &err);
    if (!b) { std::printf("battle error: %s\n", err.c_str()); return 1; }
    b->run();
    std::string j = b->eventsJsonl();
    uint64_t h = 1469598103934665603ULL;
    for (unsigned char c : j) { h ^= c; h *= 1099511628211ULL; }
    std::printf("events=%zu fnv=%016llx\n", j.size(), (unsigned long long)h);
  }
  return 0;
}
