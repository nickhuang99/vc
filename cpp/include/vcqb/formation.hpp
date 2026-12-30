// vcqb/formation.hpp — 8/15-cell formation map (hero 1 cell + up to 7 stacks;
// double-wide stacks occupy 2 cells → max 15, all-small → 8), adjacent swap.
#ifndef VCQB_FORMATION_HPP
#define VCQB_FORMATION_HPP

#include <stdexcept>
#include <string>
#include <vector>

#include "vcqb/creature.hpp"
#include "vcqb/hex.hpp"

namespace vcqb {

int unitFootprint(const Creature* cr);

struct FormationCell {
  int row = 0;
  int col = 0;
  bool free = true;
  bool operator==(const FormationCell& o) const { return row == o.row && col == o.col; }
  bool operator!=(const FormationCell& o) const { return !(*this == o); }
};

struct FormationUnit {
  int slot = 0;
  std::string name;
  int footprint = 1;
  std::vector<FormationCell> cells;
};

struct Formation {
  FormationCell hero;
  std::vector<FormationUnit> units;

  int cells() const {
    int n = 1;
    for (const auto& u : units) n += u.footprint;
    return n;
  }
  bool adjacent(int slotA, int slotB) const;
  // swap exchanges positions of two units; returns "" on success, else an error code
  // ("unknown" | "not_adjacent" | "occluded").
  std::string swap(int slotA, int slotB);
};

// error codes matching the Go ErrFormationFull / ErrSwapNotAdjacent / ErrSwapOccluded
struct FormationError : std::runtime_error {
  std::string code;
  FormationError(const std::string& c, const std::string& m) : std::runtime_error(m), code(c) {}
};

Formation newFormation(const std::vector<std::vector<bool>>& free, const std::vector<int>& footprints,
                       const std::string& marchForm);

// battleHexFromStrategic maps a strategic cell onto the battle field for a side.
int battleHexFromStrategic(const Field& f, Side side, FormationCell cell, int slot, const std::string& formation,
                           const std::vector<int>& obstacles, const std::vector<bool>& doubleWide, bool fixEdge,
                           bool* ok);

}  // namespace vcqb

#endif  // VCQB_FORMATION_HPP
