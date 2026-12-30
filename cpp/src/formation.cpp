// vcqb/formation.cpp — 8/15-cell formation map.
#include "vcqb/formation.hpp"

#include <algorithm>

namespace vcqb {

int unitFootprint(const Creature* cr) { return (cr && cr->doubleWide) ? 2 : 1; }

static bool adjacentCells(const FormationCell& a, const FormationCell& b) {
  int dr = a.row - b.row;
  if (dr < 0) dr = -dr;
  int dc = a.col - b.col;
  if (dc < 0) dc = -dc;
  return dr + dc == 1;
}

static const std::vector<FormationCell>* cellsOf(const Formation& f, int slot) {
  for (const auto& u : f.units) {
    if (u.slot == slot) return &u.cells;
  }
  return nullptr;
}

bool Formation::adjacent(int slotA, int slotB) const {
  const auto* a = cellsOf(*this, slotA);
  const auto* b = cellsOf(*this, slotB);
  if (!a || !b) return false;
  for (const auto& ca : *a) {
    for (const auto& cb : *b) {
      if (adjacentCells(ca, cb)) return true;
    }
  }
  return false;
}

std::string Formation::swap(int slotA, int slotB) {
  int ia = -1, ib = -1;
  for (size_t i = 0; i < units.size(); i++) {
    if (units[i].slot == slotA) ia = static_cast<int>(i);
    if (units[i].slot == slotB) ib = static_cast<int>(i);
  }
  if (ia < 0 || ib < 0) return "unknown";
  if (!adjacent(slotA, slotB)) return "not_adjacent";
  if (units[static_cast<size_t>(ia)].cells.size() != units[static_cast<size_t>(ib)].cells.size()) return "occluded";
  std::swap(units[static_cast<size_t>(ia)].cells, units[static_cast<size_t>(ib)].cells);
  return "";
}

Formation newFormation(const std::vector<std::vector<bool>>& free, const std::vector<int>& footprints,
                       const std::string& marchForm) {
  if (footprints.size() > 7) {
    throw FormationError("too_many", "formation: " + std::to_string(footprints.size()) + " stacks > 7 slots");
  }
  int rows = static_cast<int>(free.size());
  int cols = rows > 0 ? static_cast<int>(free[0].size()) : 0;
  auto at = [&](int r, int c) {
    if (r < 0 || r >= rows || c < 0 || c >= cols) return false;
    return free[static_cast<size_t>(r)][static_cast<size_t>(c)];
  };
  std::vector<FormationCell> order;
  if (marchForm == "row") {
    for (int r = 0; r < rows; r++)
      for (int c = 0; c < cols; c++)
        if (at(r, c)) order.push_back(FormationCell{r, c, true});
  } else {
    for (int c = 0; c < cols; c++)
      for (int r = 0; r < rows; r++)
        if (at(r, c)) order.push_back(FormationCell{r, c, true});
  }
  std::vector<std::vector<bool>> used(static_cast<size_t>(rows), std::vector<bool>(static_cast<size_t>(cols), false));
  auto isFree = [&](const FormationCell& cell) {
    return cell.row >= 0 && cell.row < rows && cell.col >= 0 && cell.col < cols &&
           at(cell.row, cell.col) && !used[static_cast<size_t>(cell.row)][static_cast<size_t>(cell.col)];
  };
  auto take = [&](const FormationCell& cell) {
    used[static_cast<size_t>(cell.row)][static_cast<size_t>(cell.col)] = true;
    return cell;
  };
  Formation f;
  bool foundHero = false;
  for (const auto& c : order) {
    if (isFree(c)) {
      f.hero = take(c);
      foundHero = true;
      break;
    }
  }
  if (!foundHero) throw FormationError("full", "formation exceeds the 8/15 cell envelope (hero 1 cell + 7 stacks)");
  for (size_t slot = 0; slot < footprints.size(); slot++) {
    int fp = footprints[slot];
    if (fp != 1 && fp != 2) {
      throw FormationError("bad_footprint", "formation: slot " + std::to_string(slot) + " footprint " +
                                                std::to_string(fp) + " must be 1 or 2");
    }
    std::vector<FormationCell> cells;
    for (const auto& c : order) {
      if (static_cast<int>(cells.size()) == fp) break;
      if (isFree(c)) cells.push_back(take(c));
    }
    if (static_cast<int>(cells.size()) < fp) {
      throw FormationError("full", "formation exceeds the 8/15 cell envelope (hero 1 cell + 7 stacks)");
    }
    FormationUnit u;
    u.slot = static_cast<int>(slot);
    u.footprint = fp;
    u.cells = cells;
    f.units.push_back(u);
  }
  return f;
}

int battleHexFromStrategic(const Field& f, Side side, FormationCell cell, int slot, const std::string& formation,
                           const std::vector<int>& obstacles, const std::vector<bool>& doubleWide, bool fixEdge,
                           bool* ok) {
  int rows = f.height();
  int yy = cell.row;
  if (yy >= rows) yy = rows - 1;
  int xx = side == kSideA ? 1 + cell.col : f.width() - 2 - cell.col;
  std::string sideName = side == kSideB ? "defender" : "attacker";
  std::vector<int> defaults = f.placeStacks(sideName, slot + 1, formation, obstacles, doubleWide, fixEdge);
  auto fallback = [&]() {
    if (ok) *ok = true;
    if (slot < static_cast<int>(defaults.size())) return defaults[static_cast<size_t>(slot)];
    return defaults.empty() ? kInvalid : defaults.back();
  };
  if (xx <= 0 || xx >= f.width() - 1) return fallback();
  bool xyOk = false;
  int h = f.xyToHex(xx, yy, &xyOk);
  if (!xyOk || !f.available(h) || containsInt(obstacles, h)) return fallback();
  if (slot < static_cast<int>(doubleWide.size()) && doubleWide[static_cast<size_t>(slot)]) {
    int other = f.occupiedHex(h, true, side);
    if (!f.available(other) || containsInt(obstacles, other)) return fallback();
  }
  if (ok) *ok = true;
  return h;
}

}  // namespace vcqb
