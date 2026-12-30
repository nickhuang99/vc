// vcqb/hex.hpp — 17x11 hex battlefield geometry (clean-room port of the VC
// Go internal/qb field model: odd-r offset, side columns, layouts, edge fix).
#ifndef VCQB_HEX_HPP
#define VCQB_HEX_HPP

#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace vcqb {

constexpr int kWidth = 17;
constexpr int kHeight = 11;
constexpr int kSize = kWidth * kHeight;
constexpr int kInvalid = -1;
constexpr int kInfiniteDist = 1000000;

// Direction enum (same order as the Go Dir constants).
enum Dir {
  DTopLeft = 0,
  DTopRight,
  DRight,
  DBottomRight,
  DBottomLeft,
  DLeft,
  DTop,
  DBottom,
  DNone = -1
};
constexpr Dir kHexDirs[6] = {DTopLeft, DTopRight, DRight, DBottomRight, DBottomLeft, DLeft};

// Accessibility classes.
constexpr int kAccAccessible = 0;
constexpr int kAccSideColumn = 1;
constexpr int kAccAliveStack = 2;
constexpr int kAccObstacle = 3;
constexpr int kAccGate = 5;

// Side: 0 = attacker (A), 1 = defender (B).
using Side = int;
constexpr Side kSideA = 0;
constexpr Side kSideB = 1;

// Field is a battlefield geometry; only the 17x11 default carries the VCMI
// default layout table (the scaled layout path is not needed by T5's
// scenarios; a non-default geometry is refused loudly).
struct Field {
  int w = kWidth;
  int h = kHeight;
  std::vector<std::vector<int>> neigh;              // per hex neighbour list
  std::vector<std::vector<int>> layouts_att_loose;  // layouts[count-1]
  std::vector<std::vector<int>> layouts_att_tight;
  std::vector<std::vector<int>> layouts_def_loose;
  std::vector<std::vector<int>> layouts_def_tight;

  int width() const { return w; }
  int height() const { return h; }
  int size() const { return w * h; }
  bool valid(int hx) const { return hx >= 0 && hx < w * h; }
  int x(int hx) const { return hx % w; }
  int y(int hx) const { return hx / w; }
  bool available(int hx) const { return valid(hx) && x(hx) > 0 && x(hx) < w - 1; }
  int xyToHex(int xx, int yy, bool* ok = nullptr) const {
    if (xx < 0 || xx >= w || yy < 0 || yy >= h) {
      if (ok) *ok = false;
      return kInvalid;
    }
    if (ok) *ok = true;
    return xx + yy * w;
  }
  int moveInDirection(int hx, Dir d, bool mustBeValid, bool* ok) const;
  int distance(int a, int b) const;
  Dir mutualPosition(int hex1, int hex2) const;
  const std::vector<int>& neighbourList(int hx) const;
  std::vector<int> neighbouringTiles(int hx) const;
  int occupiedHex(int pos, bool doubleWide, Side side) const;
  std::vector<int> unitHexes(int pos, bool doubleWide, Side side) const;
  std::vector<int> surroundingHexes(int pos, bool doubleWide, Side side) const;
  bool isHexInFront(int hex1, int testHex, Side side) const;
  bool isToReverse(int attackerPos, Side attackerSide, int defenderPos, bool defenderDW, bool attackerDW,
                   Side defenderSide) const;
  std::vector<int> baseAccessibility() const;
  std::vector<int> buildAccessibility(const std::vector<int>& stackHexes, const std::vector<int>& obstacles) const;
  bool tileAccessible(const std::vector<int>& acc, int tile, Side side) const;
  bool hexAccessible(const std::vector<int>& acc, int tile, bool doubleWide, Side side) const;
  void reachability(const std::vector<int>& acc, int start, bool doubleWide, Side side, bool flying,
                    const std::vector<int>& known, std::vector<int>& dist, std::vector<int>& pred) const;
  bool inObstacle(const std::vector<int>& acc, int hx, bool doubleWide, Side side, const std::vector<int>& known) const;
  std::vector<int> availableHexes(const std::vector<int>& dist, int speed) const;
  bool isMeleeAttackPossible(int attackerPos, bool attackerDW, Side attackerSide, int defenderPos, bool defenderDW,
                             Side defenderSide) const;
  const std::vector<std::vector<int>>& layoutTable(const std::string& sideName, const std::string& formation) const;
  std::vector<int> defaultPositions(const std::string& sideName, int count, const std::string& formation) const;
  std::vector<int> placeStacks(const std::string& sideName, int count, const std::string& formation,
                               const std::vector<int>& obstacles, const std::vector<bool>& doubleWide,
                               bool fixEdge) const;
};

bool containsInt(const std::vector<int>& list, int v);

// defaultField returns the shared 17x11 field.
const Field& defaultField();

}  // namespace vcqb

#endif  // VCQB_HEX_HPP
