// dual-compile driver for hex.cpp: prints geometry facts as deterministic output.
#include <cstdio>
#include "vcqb/hex.hpp"
int main() {
  using namespace vcqb;
  const Field& f = defaultField();
  int bad = 0;
  for (int i = 0; i < kSize; i++) {
    const auto& nb = f.neighbouringTiles(i);
    for (int n : nb) if (!f.valid(n)) bad++;
  }
  std::printf("size=%d w=%d h=%d bad_neighbours=%d dist(86,100)=%d reverse=%d\n", f.size(), f.width(), f.height(),
              bad, f.distance(86, 100), f.isToReverse(86, kSideA, 100, false, false, kSideB) ? 1 : 0);
  std::vector<int> pos = f.placeStacks("attacker", 5, "loose", {}, {false, true, false, true, false}, true);
  for (int p : pos) std::printf("%d ", p);
  std::printf("\n");
  std::vector<int> acc = f.buildAccessibility({86}, {});
  std::vector<int> dist, pred;
  f.reachability(acc, 86, false, kSideA, false, {}, dist, pred);
  std::vector<int> avail = f.availableHexes(dist, 4);
  std::printf("avail=%zu\n", avail.size());
  return 0;
}
