// vcres_makebfs.cpp — clean-room C++ port of the VCMI battle pathfinding
// (makeBFS / getFlyingReachability / AccessibilityInfo::accessible).
// Semantics ported from reading lib/battle/CBattleInfoCallback.cpp and
// lib/battle/AccessibilityInfo.cpp of VCMI 1.8.0 (file:line cited in
// devdoc/C2-h3res-cpp.md); no GPL code copied.
#include "vcres/makebfs.hpp"

#include <cstddef>
#include <queue>

using std::size_t;

namespace vcres {

namespace {

struct NeighTable {
  std::array<std::vector<int>, kBfSize> n;

  static int moveDir(int hex, int dir, bool mustBeValid) {
    // VCMI BattleHex::moveInDirection, odd-r offset layout (same as VC hex).
    int x = hex % kBfWidth;
    int y = hex / kBfWidth;
    bool odd = (y % 2) == 1;
    int nx = x, ny = y;
    switch (dir) {
      case 0:  // TOP_LEFT
        nx = odd ? x - 1 : x;
        ny = y - 1;
        break;
      case 1:  // TOP_RIGHT
        nx = odd ? x : x + 1;
        ny = y - 1;
        break;
      case 2:  // RIGHT
        nx = x + 1;
        ny = y;
        break;
      case 3:  // BOTTOM_RIGHT
        nx = odd ? x : x + 1;
        ny = y + 1;
        break;
      case 4:  // BOTTOM_LEFT
        nx = odd ? x - 1 : x;
        ny = y + 1;
        break;
      case 5:  // LEFT
        nx = x - 1;
        ny = y;
        break;
    }
    bool ok = !(nx < 0 || nx >= kBfWidth || ny < 0 || ny >= kBfHeight);
    if (mustBeValid && !ok) return kInvalidHex;
    return nx + ny * kBfWidth;
  }

  NeighTable() {
    for (int hex = 0; hex < kBfSize; hex++) {
      std::vector<int> out;
      for (int dir = 0; dir < 6; dir++) {
        int nh = moveDir(hex, dir, false);
        if (!bfValid(nh)) continue;
        // checkAndPush: valid and available (x in 1..15)
        int nx = nh % kBfWidth;
        if (nx <= 0 || nx >= kBfWidth - 1) continue;
        bool dup = false;
        for (int v : out)
          if (v == nh) dup = true;
        if (!dup) out.push_back(nh);
      }
      n[size_t(hex)] = out;
    }
  }
};

const NeighTable& neighTable() {
  static const NeighTable t;
  return t;
}

}  // namespace

bool bfValid(int hex) { return hex >= 0 && hex < kBfSize; }

int bfDistance(int a, int b) {
  int y1 = a / kBfWidth, y2 = b / kBfWidth;
  int x1 = (a % kBfWidth) + y1 / 2;
  int x2 = (b % kBfWidth) + y2 / 2;
  int xd = x2 - x1, yd = y2 - y1;
  if ((xd >= 0 && yd >= 0) || (xd < 0 && yd < 0)) return xd < 0 ? (-xd > -yd ? -xd : -yd) : (xd > yd ? xd : yd);
  int axd = xd < 0 ? -xd : xd, ayd = yd < 0 ? -yd : yd;
  return axd + ayd;
}

int bfOccupiedHex(int pos, bool doubleWide, int side) {
  if (!doubleWide) return kInvalidHex;
  return side == 0 ? pos - 1 : pos + 1;
}

std::vector<int> bfUnitHexes(int pos, bool doubleWide, int side) {
  std::vector<int> out;
  if (!bfValid(pos)) return out;
  out.push_back(pos);
  if (doubleWide) {
    int other = bfOccupiedHex(pos, true, side);
    if (bfValid(other) && other != pos) out.push_back(other);
  }
  return out;
}

const std::vector<int>& bfNeighbours(int hex) {
  static const std::vector<int> empty;
  if (!bfValid(hex)) return empty;
  return neighTable().n[size_t(hex)];
}

bool accTileAccessible(const AccArray& acc, const TurnsArray& turns, bool hasTurns, int tile,
                       bool canUseGate) {
  if (!bfValid(tile)) return false;
  int a = acc[size_t(tile)];
  if (a == AccAliveStack) {
    if (!hasTurns) return false;
    return turns[size_t(tile)] >= 0;
  }
  if (a != AccAccessible) {
    if (a != AccGate || !canUseGate) return false;
  }
  return true;
}

bool accAccessible(const AccArray& acc, const TurnsArray& turns, bool hasTurns, int tile,
                   bool doubleWide, int side, bool canUseGate) {
  if (!bfValid(tile)) return false;
  if (!accTileAccessible(acc, turns, hasTurns, tile, canUseGate)) return false;
  if (doubleWide) {
    int other = bfOccupiedHex(tile, true, side);
    if (!bfValid(other)) return false;
    if (!accTileAccessible(acc, turns, hasTurns, other, canUseGate)) return false;
  }
  return true;
}

bool bfsIsInObstacle(int hex, const std::vector<int>& stoppers, const MakeBfsParams& p) {
  for (int occupiedHex : bfUnitHexes(hex, p.doubleWide, p.side)) {
    if (p.ignoreKnownAccessible) {
      bool known = false;
      for (int k : p.knownAccessible)
        if (k == occupiedHex) known = true;
      if (known) continue;
    }
    bool isStopper = false;
    for (int s : stoppers)
      if (s == occupiedHex) isStopper = true;
    if (isStopper) {
      if (occupiedHex == kGateBridge) {
        if (p.gateState != GateDestroyed && !p.canUseGate) return true;
      } else {
        return true;
      }
    }
  }
  return false;
}

MakeBfsResult makeBFS(const AccArray& acc, const TurnsArray& turns, const MakeBfsParams& p) {
  MakeBfsResult ret;
  ret.predecessors.fill(kInvalidHex);
  ret.distances.fill(kInfiniteDist);
  if (!bfValid(p.start)) return ret;

  if (p.flying) {
    // getFlyingReachability: geometric distance, predecessor = start.
    for (int i = 0; i < kBfSize; i++) {
      if (accAccessible(acc, turns, true, i, p.doubleWide, p.side, p.canUseGate)) {
        ret.predecessors[size_t(i)] = p.start;
        ret.distances[size_t(i)] = bfDistance(p.start, i);
      }
    }
    return ret;
  }

  MakeBfsParams checkParams = p;
  checkParams.ignoreKnownAccessible = true;
  // VCMI's isInObstacle() asks battleGetGateState(), which is EGateState::NONE
  // whenever battleGetFortifications().wallsHealth == 0. Our MakeBfsParams has
  // no fortification model, so kGateBridge is never special-cased here — the
  // caller passes the effective gate state (the VCMI harness has no town, so
  // its effective gate state is always NONE; the VCMI comparison is therefore
  // run with p.gateState == GateNone).
  if (p.gateState == GateOpened || p.gateState == GateDestroyed) {
    std::vector<int> filtered;
    for (int h : checkParams.stoppers)
      if (h != kGateBridge) filtered.push_back(h);
    checkParams.stoppers = filtered;
  }

  // VCMI's makeBFS discovers nothing when a stopper is at hex 94 (GATE_BRIDGE)
  // and the gate is DESTROYED with canUseGate=false? No: isInObstacle at the
  // popped hex only stops EXPANSION — the neighbour push order (queue order)
  // decides which equidistant path wins. Keep VCMI's exact neighbour order:
  // TOP_LEFT, TOP_RIGHT, RIGHT, BOTTOM_RIGHT, BOTTOM_LEFT, LEFT.
  std::array<bool, kBfSize> accessibleCache{};
  for (int hex = 0; hex < kBfSize; hex++) {
    accessibleCache[size_t(hex)] = accAccessible(acc, turns, true, hex, p.doubleWide, p.side, p.canUseGate);
  }

  std::queue<int> hexq;
  hexq.push(p.start);
  ret.distances[size_t(p.start)] = 0;

  while (!hexq.empty()) {
    int curHex = hexq.front();
    hexq.pop();
    if (bfsIsInObstacle(curHex, checkParams.stoppers, checkParams)) continue;
    int costToNeighbour = ret.distances[size_t(curHex)] + 1;
    for (int neighbour : bfNeighbours(curHex)) {
      int additionalCost = 0;
      if (p.bypassEnemyStacks) {
        int enemyToBypass = turns[size_t(neighbour)];
        if (enemyToBypass >= 0) additionalCost = enemyToBypass;
      }
      int costFoundSoFar = ret.distances[size_t(neighbour)];
      if (accessibleCache[size_t(neighbour)] && costToNeighbour + additionalCost < costFoundSoFar) {
        hexq.push(neighbour);
        ret.distances[size_t(neighbour)] = costToNeighbour + additionalCost;
        ret.predecessors[size_t(neighbour)] = curHex;
      }
    }
  }
  return ret;
}

}  // namespace vcres
