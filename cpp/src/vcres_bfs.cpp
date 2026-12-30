// vcres_bfs.cpp — stdin/stdout driver for the clean-room C++ makeBFS.
//
// Protocol (identical to the VCMI harness, so outputs diff line for line):
//   stdin : CASE <id> <start> <dw> <side> <canUseGate> <flying> <bypass>
//           <ignoreKnown> <gateState> <nstop> <stop...> <187> <acc...>
//           <187> <turns...> <knownCount> <known...>
//   stdout: CASE <id> <187 distances> | <187 predecessors>
//
// With --gen N it instead emits the deterministic comparison case set to
// stdout (no stdin read), covering ground BFS, double-wide, gates, side
// columns, obstacles, stoppers, bypassEnemyStacks costs and flying.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "vcres/makebfs.hpp"

using namespace vcres;

namespace {

struct Rng {
  uint64_t s;
  explicit Rng(uint64_t seed) : s(seed) {}
  uint32_t next() {
    s += 0x9E3779B97F4A7C15ull;
    uint64_t z = s;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return uint32_t((z ^ (z >> 31)) >> 32);
  }
  int range(int n) { return int(next() % uint32_t(n)); }
};

void emitCase(const std::string& id, int start, bool dw, int side, bool canUseGate, bool flying,
              bool bypass, bool ignore, int gateState, const std::vector<int>& stops,
              const AccArray& acc, const TurnsArray& turns, const std::vector<int>& known) {
  std::printf("CASE %s %d %d %d %d %d %d %d %d %zu", id.c_str(), start, dw ? 1 : 0, side,
              canUseGate ? 1 : 0, flying ? 1 : 0, bypass ? 1 : 0, ignore ? 1 : 0, gateState,
              stops.size());
  for (int h : stops) std::printf(" %d", h);
  std::printf(" %d", kBfSize);
  for (int i = 0; i < kBfSize; i++) std::printf(" %d", acc[size_t(i)]);
  std::printf(" %d", kBfSize);
  for (int i = 0; i < kBfSize; i++) std::printf(" %d", int(turns[size_t(i)]));
  std::printf(" %zu", known.size());
  for (int h : known) std::printf(" %d", h);
  std::printf("\n");
}

AccArray baseAcc() {
  AccArray a;
  a.fill(AccAccessible);
  for (int y = 0; y < kBfHeight; y++) {
    a[size_t(y * kBfWidth)] = AccSideColumn;
    a[size_t(kBfWidth - 1 + y * kBfWidth)] = AccSideColumn;
  }
  return a;
}

int generate(int n) {
  for (int c = 0; c < n; c++) {
    Rng r(uint64_t(0x5EED0000 + c));
    AccArray acc = baseAcc();
    TurnsArray turns;
    turns.fill(-1);
    // random obstacles / alive stacks / gates
    int nObs = r.range(6);
    for (int i = 0; i < nObs; i++) {
      int h = 1 + r.range(kBfWidth - 2) + r.range(kBfHeight) * kBfWidth;
      if (h < 0 || h >= kBfSize) continue;
      acc[size_t(h)] = (r.range(2) == 0) ? AccObstacle : AccAliveStack;
    }
    if (r.range(3) == 0) {
      acc[size_t(95)] = AccGate;
      acc[size_t(96)] = AccGate;
    }
    if (r.range(4) == 0) acc[size_t(110)] = AccUnavailable;
    int start;
    do {
      start = 1 + r.range(kBfWidth - 2) + r.range(kBfHeight) * kBfWidth;
    } while (acc[size_t(start)] != AccAccessible);
    bool dw = r.range(2) == 0;
    int side = r.range(2);
    bool canUseGate = r.range(2) == 0;
    bool flying = r.range(4) == 0;
    bool bypass = r.range(3) == 0;
    bool ignore = r.range(2) == 0;
    int gateState = 0;  // harness battle has no town -> effective EGateState::NONE
    // turns array: a few alive stacks are destructible with a cost
    if (bypass) {
      for (int i = 0; i < kBfSize; i++) {
        if (acc[size_t(i)] == AccAliveStack && r.range(2) == 0) turns[size_t(i)] = int16_t(r.range(4));
      }
    }
    std::vector<int> stops;
    if (r.range(2) == 0) {
      int ns = 1 + r.range(3);
      for (int i = 0; i < ns; i++) {
        int h = 1 + r.range(kBfWidth - 2) + r.range(kBfHeight) * kBfWidth;
        stops.push_back(h);
      }
    }
    std::vector<int> known = bfUnitHexes(start, dw, side);
    if (flying) {
      // VCMI's getFlyingReachability does NOT take an accessibility array: it
      // recomputes getAccessibility(*knownAccessible) from the battle state.
      // Our harness battle is flat (side columns only), so restrict flying
      // cases to that same accessibility + the mover's known hexes.
      acc = baseAcc();
      for (int k : known) acc[size_t(k)] = AccAccessible;
    }
    std::ostringstream id;
    id << "g" << c;
    emitCase(id.str(), start, dw, side, canUseGate, flying, bypass, ignore, gateState, stops, acc,
             turns, known);
  }
  return 0;
}

int handle(const std::string& line) {
  std::istringstream ss(line);
  std::string tag, id;
  ss >> tag >> id;
  if (tag != "CASE") return 0;
  int start, dw, side, canUseGate, flying, bypass, ignore, gateState, nstop;
  ss >> start >> dw >> side >> canUseGate >> flying >> bypass >> ignore >> gateState >> nstop;
  std::vector<int> stops;
  stops.resize(static_cast<size_t>(nstop));
  for (int i = 0; i < nstop; i++) ss >> stops[static_cast<size_t>(i)];
  int n = 0;
  ss >> n;
  AccArray acc;
  for (int i = 0; i < kBfSize; i++) {
    int v = 0;
    ss >> v;
    acc[size_t(i)] = v;
  }
  int nt = 0;
  ss >> nt;
  TurnsArray turns;
  for (int i = 0; i < kBfSize; i++) {
    int v = -1;
    ss >> v;
    turns[size_t(i)] = int16_t(v);
  }
  int nk = 0;
  ss >> nk;
  MakeBfsParams p;
  for (int i = 0; i < nk; i++) {
    int h = 0;
    ss >> h;
    p.knownAccessible.push_back(h);
  }
  p.start = start;
  p.doubleWide = dw != 0;
  p.side = side;
  p.canUseGate = canUseGate != 0;
  p.flying = flying != 0;
  p.bypassEnemyStacks = bypass != 0;
  p.ignoreKnownAccessible = ignore != 0;
  p.gateState = gateState;
  p.stoppers = stops;
  MakeBfsResult r = makeBFS(acc, turns, p);
  std::printf("CASE %s", id.c_str());
  for (int i = 0; i < kBfSize; i++) std::printf(" %d", r.distances[size_t(i)]);
  std::printf(" |");
  for (int i = 0; i < kBfSize; i++) std::printf(" %d", r.predecessors[size_t(i)]);
  std::printf("\n");
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc >= 3 && std::string(argv[1]) == "--gen") return generate(std::atoi(argv[2]));
  std::string line;
  while (std::getline(std::cin, line)) {
    if (!line.empty()) handle(line);
  }
  return 0;
}
