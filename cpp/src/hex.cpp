// vcqb/hex.cpp — 17x11 hex battlefield geometry.
#include "vcqb/hex.hpp"

#include <algorithm>
#include <stdexcept>

namespace vcqb {

bool containsInt(const std::vector<int>& list, int v) {
  for (int x : list) {
    if (x == v) return true;
  }
  return false;
}

namespace {

int iabs(int v) { return v < 0 ? -v : v; }

const std::vector<std::vector<int>> kAttLoose = {
    {86}, {35, 137}, {35, 86, 137}, {1, 69, 103, 171}, {1, 35, 86, 137, 171},
    {1, 35, 69, 103, 137, 171}, {1, 35, 69, 86, 103, 137, 171}};
const std::vector<std::vector<int>> kAttTight = {
    {86}, {69, 103}, {69, 86, 103}, {35, 69, 103, 137}, {35, 69, 86, 103, 137},
    {1, 35, 69, 103, 137, 171}, {1, 35, 69, 86, 103, 137, 171}};
const std::vector<std::vector<int>> kDefLoose = {
    {100}, {49, 151}, {49, 100, 151}, {15, 83, 117, 185}, {15, 49, 100, 151, 185},
    {15, 49, 83, 117, 151, 185}, {15, 49, 83, 100, 117, 151, 185}};
const std::vector<std::vector<int>> kDefTight = {
    {100}, {83, 117}, {83, 100, 117}, {49, 83, 117, 151}, {49, 83, 100, 117, 151},
    {15, 49, 83, 117, 151, 185}, {15, 49, 83, 100, 117, 151, 185}};

Field buildField() {
  Field f;
  f.w = kWidth;
  f.h = kHeight;
  f.neigh.assign(f.w * f.h, std::vector<int>());
  for (int i = 0; i < f.w * f.h; i++) {
    std::vector<int> out;
    for (int k = 0; k < 6; k++) {
      bool ok = false;
      int n = f.moveInDirection(i, kHexDirs[k], true, &ok);
      if (ok && f.valid(n) && !containsInt(out, n)) out.push_back(n);
    }
    f.neigh[static_cast<size_t>(i)] = out;
  }
  f.layouts_att_loose = kAttLoose;
  f.layouts_att_tight = kAttTight;
  f.layouts_def_loose = kDefLoose;
  f.layouts_def_tight = kDefTight;
  return f;
}

}  // namespace

const Field& defaultField() {
  static const Field f = buildField();
  return f;
}

int Field::moveInDirection(int hx, Dir d, bool mustBeValid, bool* ok) const {
  int xx = x(hx);
  int yy = y(hx);
  bool odd = (yy % 2) == 1;
  int nx = xx;
  int ny = yy;
  switch (d) {
    case DTopLeft:
      nx = odd ? xx - 1 : xx;
      ny = yy - 1;
      break;
    case DTopRight:
      nx = odd ? xx : xx + 1;
      ny = yy - 1;
      break;
    case DRight:
      nx = xx + 1;
      ny = yy;
      break;
    case DBottomRight:
      nx = odd ? xx : xx + 1;
      ny = yy + 1;
      break;
    case DBottomLeft:
      nx = odd ? xx - 1 : xx;
      ny = yy + 1;
      break;
    case DLeft:
      nx = xx - 1;
      ny = yy;
      break;
    case DNone:
      if (ok) *ok = true;
      return hx;
    default:
      if (ok) *ok = false;
      return kInvalid;
  }
  if (nx < 0 || nx >= w || ny < 0 || ny >= h) {
    if (mustBeValid) {
      if (ok) *ok = false;
      return kInvalid;
    }
  }
  if (ok) *ok = true;
  return nx + ny * w;
}

int Field::distance(int a, int b) const {
  int y1 = y(a), y2 = y(b);
  int x1 = x(a) + y1 / 2;
  int x2 = x(b) + y2 / 2;
  int xd = x2 - x1;
  int yd = y2 - y1;
  if ((xd >= 0 && yd >= 0) || (xd < 0 && yd < 0)) {
    return iabs(xd) > iabs(yd) ? iabs(xd) : iabs(yd);
  }
  return iabs(xd) + iabs(yd);
}

Dir Field::mutualPosition(int hex1, int hex2) const {
  for (int k = 0; k < 6; k++) {
    bool ok = false;
    int n = moveInDirection(hex1, kHexDirs[k], true, &ok);
    if (ok && n == hex2) return kHexDirs[k];
  }
  return DNone;
}

std::vector<int> Field::neighbouringTiles(int hx) const {
  if (!valid(hx)) return {};
  return neigh[static_cast<size_t>(hx)];
}

int Field::occupiedHex(int pos, bool doubleWide, Side side) const {
  if (!doubleWide) return kInvalid;
  return side == kSideA ? pos - 1 : pos + 1;
}

std::vector<int> Field::unitHexes(int pos, bool doubleWide, Side side) const {
  std::vector<int> out;
  if (!valid(pos)) return out;
  if (!doubleWide) {
    out.push_back(pos);
    return out;
  }
  int other = occupiedHex(pos, true, side);
  if (!valid(other)) {
    out.push_back(pos);
    return out;
  }
  out.push_back(pos);
  out.push_back(other);
  return out;
}

std::vector<int> Field::surroundingHexes(int pos, bool doubleWide, Side side) const {
  if (!doubleWide) return neighbourList(pos);
  std::vector<int> out;
  auto push = [&](int base, Dir d) {
    bool ok = false;
    int n = moveInDirection(base, d, false, &ok);
    if (ok && available(n) && !containsInt(out, n)) out.push_back(n);
  };
  if (side == kSideA) {
    int other = pos - 1;
    const Dir ds1[5] = {DTopLeft, DTopRight, DRight, DBottomRight, DBottomLeft};
    for (Dir d : ds1) push(pos, d);
    const Dir ds2[3] = {DBottomLeft, DLeft, DTopLeft};
    for (Dir d : ds2) push(other, d);
    return out;
  }
  int other = pos + 1;
  push(pos, DTopLeft);
  const Dir ds1[5] = {DTopLeft, DTopRight, DRight, DBottomRight, DBottomLeft};
  for (Dir d : ds1) push(other, d);
  const Dir ds2[2] = {DBottomLeft, DLeft};
  for (Dir d : ds2) push(pos, d);
  return out;
}

const std::vector<int>& Field::neighbourList(int hx) const {
  static const std::vector<int> empty;
  if (!valid(hx)) return empty;
  return neigh[static_cast<size_t>(hx)];
}

bool Field::isHexInFront(int hex1, int testHex, Side side) const {
  Dir m = mutualPosition(hex1, testHex);
  bool right = m == DBottomRight || m == DTopRight || m == DRight;
  bool left = m == DBottomLeft || m == DTopLeft || m == DLeft;
  return side == kSideA ? right : left;
}

bool Field::isToReverse(int attackerPos, Side attackerSide, int defenderPos, bool defenderDW, bool attackerDW,
                        Side defenderSide) const {
  if (!valid(defenderPos) || !valid(attackerPos)) return false;
  if (isHexInFront(attackerPos, defenderPos, attackerSide)) return false;
  int defOther = defenderPos;
  int attOther = defenderPos;
  if (defenderDW) {
    defOther = occupiedHex(defenderPos, true, defenderSide);
    if (isHexInFront(attackerPos, defOther, attackerSide)) return false;
  }
  if (attackerDW) {
    attOther = occupiedHex(attackerPos, true, attackerSide);
    if (isHexInFront(attOther, defenderPos, attackerSide)) return false;
  }
  if (attackerDW && defenderDW && isHexInFront(attOther, defOther, attackerSide)) return false;
  return true;
}

std::vector<int> Field::baseAccessibility() const {
  std::vector<int> acc(static_cast<size_t>(w * h), 0);
  for (int yy = 0; yy < h; yy++) {
    acc[static_cast<size_t>(yy * w)] = kAccSideColumn;
    acc[static_cast<size_t>(w - 1 + yy * w)] = kAccSideColumn;
  }
  return acc;
}

std::vector<int> Field::buildAccessibility(const std::vector<int>& stackHexes,
                                           const std::vector<int>& obstacles) const {
  std::vector<int> acc = baseAccessibility();
  for (int hx : stackHexes) {
    if (available(hx)) acc[static_cast<size_t>(hx)] = kAccAliveStack;
  }
  for (int hx : obstacles) {
    if (valid(hx)) acc[static_cast<size_t>(hx)] = kAccObstacle;
  }
  return acc;
}

bool Field::tileAccessible(const std::vector<int>& acc, int tile, Side side) const {
  if (!valid(tile)) return false;
  int a = acc[static_cast<size_t>(tile)];
  if (a == kAccAccessible) return true;
  return a == kAccGate && side == kSideB;
}

bool Field::hexAccessible(const std::vector<int>& acc, int tile, bool doubleWide, Side side) const {
  if (!valid(tile) || !tileAccessible(acc, tile, side)) return false;
  if (doubleWide) {
    int other = occupiedHex(tile, true, side);
    if (!valid(other) || !tileAccessible(acc, other, side)) return false;
  }
  return true;
}

void Field::reachability(const std::vector<int>& acc, int start, bool doubleWide, Side side, bool flying,
                         const std::vector<int>& known, std::vector<int>& dist, std::vector<int>& pred) const {
  dist.assign(static_cast<size_t>(w * h), kInfiniteDist);
  pred.assign(static_cast<size_t>(w * h), kInvalid);
  if (!valid(start)) return;
  std::vector<int> knownSet = known.empty() ? unitHexes(start, doubleWide, side) : known;
  if (flying) {
    for (int i = 0; i < w * h; i++) {
      if (hexAccessible(acc, i, doubleWide, side)) {
        pred[static_cast<size_t>(i)] = start;
        dist[static_cast<size_t>(i)] = distance(start, i);
      }
    }
    return;
  }
  dist[static_cast<size_t>(start)] = 0;
  std::vector<int> q;
  q.push_back(start);
  size_t head = 0;
  while (head < q.size()) {
    int cur = q[head++];
    if (inObstacle(acc, cur, doubleWide, side, knownSet)) continue;
    int cost = dist[static_cast<size_t>(cur)] + 1;
    for (int nb : neighbouringTiles(cur)) {
      if (hexAccessible(acc, nb, doubleWide, side) && cost < dist[static_cast<size_t>(nb)]) {
        q.push_back(nb);
        dist[static_cast<size_t>(nb)] = cost;
        pred[static_cast<size_t>(nb)] = cur;
      }
    }
  }
}

bool Field::inObstacle(const std::vector<int>& acc, int hx, bool doubleWide, Side side,
                       const std::vector<int>& known) const {
  for (int u : unitHexes(hx, doubleWide, side)) {
    if (containsInt(known, u)) continue;
    int a = acc[static_cast<size_t>(u)];
    if (a != kAccAccessible && !(a == kAccGate && side == kSideB)) return true;
  }
  return false;
}

std::vector<int> Field::availableHexes(const std::vector<int>& dist, int speed) const {
  std::vector<int> out;
  for (int i = 0; i < static_cast<int>(dist.size()) && i < w * h; i++) {
    if (dist[static_cast<size_t>(i)] < kInfiniteDist && dist[static_cast<size_t>(i)] <= speed) out.push_back(i);
  }
  return out;
}

bool Field::isMeleeAttackPossible(int attackerPos, bool attackerDW, Side attackerSide, int defenderPos,
                                  bool defenderDW, Side defenderSide) const {
  if (!valid(attackerPos) || !valid(defenderPos)) return false;
  std::vector<int> att = unitHexes(attackerPos, attackerDW, attackerSide);
  std::vector<int> def = unitHexes(defenderPos, defenderDW, defenderSide);
  for (int d : def) {
    if (containsInt(att, d)) return false;
  }
  std::vector<int> attackable = surroundingHexes(attackerPos, attackerDW, attackerSide);
  for (int d : def) {
    if (containsInt(attackable, d)) return true;
  }
  return false;
}

const std::vector<std::vector<int>>& Field::layoutTable(const std::string& sideName,
                                                        const std::string& formation) const {
  bool tight = formation == "tight";
  if (sideName == "attacker") return tight ? layouts_att_tight : layouts_att_loose;
  return tight ? layouts_def_tight : layouts_def_loose;
}

std::vector<int> Field::defaultPositions(const std::string& sideName, int count,
                                         const std::string& formation) const {
  std::string form = formation == "tight" ? "tight" : "loose";
  const auto& table = layoutTable(sideName, form);
  if (count < 1) count = 1;
  if (count > static_cast<int>(table.size())) count = static_cast<int>(table.size());
  return table[static_cast<size_t>(count - 1)];
}

std::vector<int> Field::placeStacks(const std::string& sideName, int count, const std::string& formation,
                                    const std::vector<int>& obstacles, const std::vector<bool>& doubleWide,
                                    bool fixEdge) const {
  std::vector<int> base = defaultPositions(sideName, count, formation);
  if (obstacles.empty() && !fixEdge) return base;
  Side side = sideName == "defender" ? kSideB : kSideA;
  if (fixEdge) {
    for (size_t i = 0; i < base.size(); i++) {
      int hx = base[i];
      if (i >= doubleWide.size() || !doubleWide[i] || !available(hx)) continue;
      int other = occupiedHex(hx, true, side);
      if (available(other)) continue;
      if (side == kSideB) {
        int c = hx - 1;
        if (available(c) && available(occupiedHex(c, true, side))) base[i] = c;
      } else {
        int c = hx + 1;
        if (available(c) && available(occupiedHex(c, true, side))) base[i] = c;
      }
    }
  }
  std::string form = formation == "tight" ? "tight" : "loose";
  std::vector<int> cands;
  for (const auto& slots : layoutTable(sideName, form)) {
    for (int hx : slots) cands.push_back(hx);
  }
  for (int i = 0; i < w * h; i++) {
    if (available(i)) cands.push_back(i);
  }
  std::vector<char> used(static_cast<size_t>(w * h), 0);
  auto okFootprint = [&](int hx, bool dw) {
    if (!available(hx) || used[static_cast<size_t>(hx)] || containsInt(obstacles, hx)) return false;
    if (dw) {
      int o = occupiedHex(hx, true, side);
      if (!available(o) || used[static_cast<size_t>(o)] || containsInt(obstacles, o)) return false;
    }
    return true;
  };
  std::vector<int> out(base.size());
  for (size_t i = 0; i < base.size(); i++) {
    int hx = base[i];
    bool dw = i < doubleWide.size() && doubleWide[i];
    if (!okFootprint(hx, dw)) {
      // Go's PlaceStacks detail: the candidate list is scanned for a footprint
      // that fits (a double-wide stack is dropped onto the first fitting hex).
      int repl = kInvalid;
      for (const auto& slots : layoutTable(sideName, form)) {
        for (int c : slots) {
          if (okFootprint(c, dw)) {
            repl = c;
            break;
          }
        }
        if (repl != kInvalid) break;
      }

      if (repl == kInvalid) throw std::runtime_error("not enough free hexes for stacks");
      hx = repl;
    }
    out[i] = hx;
    used[static_cast<size_t>(hx)] = true;
    if (dw) used[static_cast<size_t>(occupiedHex(hx, true, side))] = true;
  }
  return out;
}

}  // namespace vcqb
