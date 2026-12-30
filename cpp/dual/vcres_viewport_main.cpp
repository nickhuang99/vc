// dual driver for vcres_viewport.cpp: exercises the pure-logic contracts of the
// C++ unified-viewport renderer without the original LOD archives —
// scene JSON parse + validation, integer smoothstep pan, hero/unit scale
// rules, placement centre assertion, PNG/GIF writers. g++ and ftlc must
// produce identical output.
#include <cstdio>
#include <string>
#include <vector>

#include "vcres/sha256.hpp"
#include "vcres/viewport.hpp"

using namespace vcres;

namespace {

// A tiny synthetic 8x6 scene with one hero + 2 stacks (1 big + 1 small).
const char* kSceneOk =
    "{\"name\":\"probe\",\"seed\":7,\"cols\":8,\"rows\":6,\"tile\":32,"
    "\"terrain\":[1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,"
    "1,1,1,1,1,1,1,11],"
    "\"hero_def\":\"AH00_.def\",\"hero\":{\"name\":\"h\",\"def\":\"AH00_.def\",\"x\":1,\"y\":1},"
    "\"stacks\":[{\"name\":\"a\",\"def\":\"D1.def\",\"big\":true,\"x\":2,\"y\":1,\"count\":2},"
    "{\"name\":\"b\",\"def\":\"D2.def\",\"big\":false,\"x\":1,\"y\":2,\"count\":3}],"
    "\"view_cols\":8,\"view_rows\":6}";

}  // namespace

int main() {
  VpScene sc;
  std::string err;
  bool ok = vpSceneParse(kSceneOk, sc, &err);
  // invalid: overlapping stack on the hero cell -> must be refused
  std::string badScene = std::string(kSceneOk);
  size_t p = badScene.find("\"x\":2,\"y\":1");
  badScene.replace(p, 13, "\"x\":1,\"y\":1");
  VpScene bad;
  std::string err2;
  bool badOk = vpSceneParse(badScene, bad, &err2);

  // pan: integer smoothstep over 5 steps between (5,4) tiles and (0,0)
  int x0 = 5 * 32, y0 = 4 * 32;
  std::vector<int> pans;
  for (int i = 0; i < 5; i++) {
    int x = 0, y = 0;
    vpPanPx(x0, y0, 0, 0, i, 5, &x, &y);
    pans.push_back(x);
    pans.push_back(y);
  }

  // scales
  int hn = 0, hd = 0, un = 0, ud = 0, bn = 0, bd = 0;
  vpHeroScale(32, 23, 58, &hn, &hd);
  vpUnitScale(32, false, 88, 73, &un, &ud);
  vpUnitScale(32, true, 98, 103, &bn, &bd);

  // PNG + GIF writers on a small synthetic RGB image
  RgbImage img;
  img.init(8, 6, 16, 16, 24);
  for (int i = 0; i < img.w * img.h; i++) {
    img.pix[size_t(i) * 3] = uint8_t(i * 37 & 255);
    img.pix[size_t(i) * 3 + 1] = uint8_t(i * 11 & 255);
    img.pix[size_t(i) * 3 + 2] = uint8_t(i * 5 & 255);
  }
  std::string psha, gsha;
  std::string perr;
  bool pngOk = vpWritePNG("/tmp/vcres-viewport-dual-probe.png", img, &psha, &perr);
  std::vector<GifFrame> gf;
  gf.push_back(GifFrame{img, 8});
  gf.push_back(GifFrame{img, 8});
  bool gifOk = vpWriteGIF("/tmp/vcres-viewport-dual-probe.gif", gf, &gsha, &perr);

  // default event script (deterministic)
  std::vector<VpEvent> ev = vpDefaultEvents(3, 424242);
  std::string evs;
  char buf[128];
  for (const auto& e : ev) {
    std::snprintf(buf, sizeof buf, "%s/%d/%d/%d;", e.kind.c_str(), e.actor, e.target, e.frames);
    evs += buf;
  }

  // placement check on a synthetic frame
  VpFrame fr;
  fr.placements.push_back(Placement{});
  fr.placements[0].name = "hero";
  fr.placements[0].hero = true;
  fr.placements[0].cellX0 = 0;
  fr.placements[0].cellY0 = 0;
  fr.placements[0].cellX1 = 32;
  fr.placements[0].cellY1 = 32;
  fr.placements[0].centreX2 = 31;
  fr.placements[0].centreY2 = 32;
  fr.placements[0].centreIn = true;
  fr.placements[0].effY0 = 1;
  fr.placements[0].effY1 = 27;  // eff height 26
  bool placeOk = vpCheckPlacements(fr, 32, nullptr);

  std::printf("scene=%d/%d cells=%d stacks=%zu bad=%d badok=%d pan=%d,%d,%d,%d,%d,%d,%d,%d,%d,%d ",
              ok ? 1 : 0, badOk ? 1 : 0, ok ? sc.cells() : -1, ok ? sc.stacks.size() : 0,
              badOk ? 1 : 0, 0, pans[0], pans[1], pans[2], pans[3], pans[4], pans[5], pans[6], pans[7],
              pans[8], pans[9]);
  std::printf("hero=%d/%d unit=%d/%d big=%d/%d png=%d:%s gif=%d:%s ev=%zu:%s place=%d\n", hn, hd, un, ud,
              bn, bd, pngOk ? 1 : 0, psha.substr(0, 16).c_str(), gifOk ? 1 : 0, gsha.substr(0, 16).c_str(),
              ev.size(), evs.c_str(), placeOk ? 1 : 0);
  return 0;
}
