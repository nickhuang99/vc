// dual driver for vcres_makebfs.cpp: runs deterministic BFS/flying cases and
// prints an FNV-1a hash over distances+predecessors (gcc vs ftlc must agree).
#include <cstdint>
#include <cstdio>
#include <vector>

#include "vcres/makebfs.hpp"

using namespace vcres;

int main() {
  AccArray acc;
  acc.fill(AccAccessible);
  for (int y = 0; y < kBfHeight; y++) {
    acc[size_t(y * kBfWidth)] = AccSideColumn;
    acc[size_t(kBfWidth - 1 + y * kBfWidth)] = AccSideColumn;
  }
  TurnsArray turns;
  turns.fill(-1);
  turns[size_t(94)] = 3;
  AccArray a2 = acc;
  a2[size_t(94)] = AccAliveStack;
  a2[size_t(100)] = AccObstacle;
  uint64_t h = 1469598103934665603ull;
  auto mix = [&](uint32_t v) {
    h ^= v;
    h *= 1099511628211ull;
  };
  for (int start : {93, 10, 110, 170}) {
    for (int flying = 0; flying <= 1; flying++) {
      for (int bypass = 0; bypass <= 1; bypass++) {
        for (int dw = 0; dw <= 1; dw++) {
          MakeBfsParams p;
          p.start = start;
          p.flying = flying != 0;
          p.bypassEnemyStacks = bypass != 0;
          p.doubleWide = dw != 0;
          p.side = 0;
          p.knownAccessible = bfUnitHexes(start, p.doubleWide, p.side);
          p.stoppers = {77};
          MakeBfsResult r = makeBFS(a2, turns, p);
          for (int i = 0; i < kBfSize; i++) {
            mix(uint32_t(r.distances[size_t(i)]));
            mix(uint32_t(r.predecessors[size_t(i)] + 2));
          }
        }
      }
    }
  }
  std::printf("makebfs fnv=%016llx\n", static_cast<unsigned long long>(h));
  return 0;
}
