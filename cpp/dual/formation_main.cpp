// dual-compile driver for formation.cpp: 8/15 envelopes + swap + mapping.
#include <cstdio>
#include "vcqb/formation.hpp"
int main() {
  using namespace vcqb;
  std::vector<std::vector<bool>> g8 = {{true, true, true, true}, {true, true, true, true}};
  Formation f8 = newFormation(g8, {1, 1, 1, 1, 1, 1, 1}, "col");
  std::vector<std::vector<bool>> g15 = {{true, true, true, true, true}, {true, true, true, true, true},
                                        {true, true, true, true, true}};
  Formation f15 = newFormation(g15, {2, 2, 2, 2, 2, 2, 2}, "col");
  Formation f32 = newFormation(g15, {2, 1, 2}, "row");
  // adjacent swap (unit0 <-> unit2 in a 3-unit grid) and a refused swap
  std::vector<std::vector<bool>> g24 = {{true, true, true, true}, {true, true, true, true}};
  Formation fsw = newFormation(g24, {1, 1, 1}, "col");
  bool adj02 = fsw.adjacent(0, 2);
  std::string sw = fsw.swap(0, 2);
  std::string swbad = fsw.swap(2, 1);
  bool ok = false;
  int hA = battleHexFromStrategic(defaultField(), kSideA, FormationCell{3, 0, true}, 0, "loose", {}, {}, true, &ok);
  std::printf("cells8=%d cells15=%d units32=%zu adj=%d swap='%s' bad='%s' morph=%d\n", f8.cells(), f15.cells(),
              f32.units.size(), adj02 ? 1 : 0, sw.c_str(), swbad.c_str(), hA);
  return 0;
}
