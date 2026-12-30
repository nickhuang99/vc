// vcres/makebfs.hpp — clean-room C++ port of the VCMI battle pathfinding
// algorithm (CBattleInfoCallback::makeBFS + getFlyingReachability, read from
// VCMI 1.8.0 lib/battle/CBattleInfoCallback.cpp:1340-1420,1547-1590 and
// lib/battle/AccessibilityInfo.cpp:17-62 as behavioural notes only; no GPL
// code was copied).
//
// Semantics reproduced:
//   - accessibility array of 8 states (ACCESSIBLE, ALIVE_STACK, OBSTACLE,
//     DESTRUCTIBLE_WALL, GATE, UNAVAILABLE, SIDE_COLUMN);
//   - accessible(tile): tileAccessibleWithGate (ALIVE_STACK only passable when
//     destructibleEnemyTurns[tile] >= 0), plus the second hex for double-wide;
//   - FIFO BFS, +1 per step, accessibleCache precomputed over all 187 hexes;
//   - stopping obstacles (stoppers): a popped hex whose unit footprint touches
//     a stopper (ignoring knownAccessible hexes) does not expand;
//   - bypassEnemyStacks: extra cost destructibleEnemyTurns[neighbour] when >= 0;
//   - flying: geometric hex distance, no BFS, predecessor = start;
//   - gate hex GATE_BRIDGE=94 special case in isInObstacle.
#ifndef VCRES_MAKEBFS_HPP
#define VCRES_MAKEBFS_HPP

#include <array>
#include <cstdint>
#include <vector>

namespace vcres {

constexpr int kBfWidth = 17;
constexpr int kBfHeight = 11;
constexpr int kBfSize = kBfWidth * kBfHeight;
constexpr int kInvalidHex = -1;
constexpr int kInfiniteDist = 1000000;
constexpr int kGateBridge = 94;

enum AccState {
  AccAccessible = 0,
  AccAliveStack = 1,
  AccObstacle = 2,
  AccDestructibleWall = 3,
  AccGate = 4,
  AccUnavailable = 5,
  AccSideColumn = 6,
};

// Numeric values mirror VCMI's EGateState (lib/constants/Enumerations.h:91).
enum GateState { GateNone = 0, GateClosed = 1, GateBlocked = 2, GateOpened = 3, GateDestroyed = 4 };

using AccArray = std::array<int, kBfSize>;
using TurnsArray = std::array<int16_t, kBfSize>;

struct MakeBfsParams {
  int start = kInvalidHex;
  bool doubleWide = false;
  int side = 0;  // 0 = attacker, 1 = defender
  bool canUseGate = false;
  bool flying = false;
  bool bypassEnemyStacks = false;
  bool ignoreKnownAccessible = false;
  int gateState = GateClosed;
  std::vector<int> knownAccessible;  // hexes treated as passable for the mover
  std::vector<int> stoppers;         // hexes with movement-stopping obstacles
};

struct MakeBfsResult {
  std::array<int, kBfSize> distances;
  std::array<int, kBfSize> predecessors;
};

bool bfValid(int hex);
int bfDistance(int a, int b);
int bfOccupiedHex(int pos, bool doubleWide, int side);
std::vector<int> bfUnitHexes(int pos, bool doubleWide, int side);
const std::vector<int>& bfNeighbours(int hex);

// tileAccessibleWithGate / accessible as in AccessibilityInfo.
bool accTileAccessible(const AccArray& acc, const TurnsArray& turns, bool hasTurns, int tile,
                       bool canUseGate);
bool accAccessible(const AccArray& acc, const TurnsArray& turns, bool hasTurns, int tile,
                   bool doubleWide, int side, bool canUseGate);

// isInObstacle (CBattleInfoCallback.cpp:1423-1441).
bool bfsIsInObstacle(int hex, const std::vector<int>& stoppers, const MakeBfsParams& p);

// makeBFS / getFlyingReachability.
MakeBfsResult makeBFS(const AccArray& acc, const TurnsArray& turns, const MakeBfsParams& p);

}  // namespace vcres

#endif  // VCRES_MAKEBFS_HPP
