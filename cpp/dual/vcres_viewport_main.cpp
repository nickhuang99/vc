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
    "1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1],"
    "\"hero_def\":\"AH00_.def\",\"hero\":{\"name\":\"h\",\"def\":\"AH00_.def\",\"x\":1,\"y\":1},"
    "\"stacks\":[{\"name\":\"a\",\"def\":\"D1.def\",\"big\":true,\"x\":2,\"y\":1,\"count\":2},"
    "{\"name\":\"b\",\"def\":\"D2.def\",\"big\":false,\"x\":1,\"y\":2,\"count\":3}],"
    "\"view_cols\":8,\"view_rows\":6}";

// C4: the doubleWide truth (VCMI creatures.json double_wide) — a small
// inline fragment with the three C4-corrected creatures.
const char* kTruth =
    "{\"0\":{\"key\":\"crusader\",\"name\":\"Crusader\",\"double_wide\":false},"
    "\"1\":{\"key\":\"pegasus\",\"name\":\"Pegasus\",\"double_wide\":true},"
    "\"2\":{\"key\":\"mage\",\"name\":\"Mage\",\"double_wide\":false}}";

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

  // C4: big == doubleWide truth check. A scene with Crusaders big=true must
  // be REFUSED against the truth (crusader double_wide=false); the corrected
  // scene (big=false) must pass; Pegasi big=false refused, big=true passes.
  VpBigTruth truth;
  std::string terr;
  bool truthOk = vpBigTruthParse(kTruth, truth, &terr);
  const char* kSceneBadBig =
      "{\"name\":\"s\",\"seed\":7,\"cols\":8,\"rows\":6,\"tile\":32,"
      "\"terrain\":[1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,"
      "1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1],"
      "\"hero_def\":\"AH00_.def\",\"hero\":{\"name\":\"h\",\"def\":\"AH00_.def\",\"x\":1,\"y\":1},"
      "\"stacks\":[{\"name\":\"Crusaders\",\"creature\":\"crusader\",\"def\":\"CBKNIG.def\",\"big\":true,\"x\":2,\"y\":1,\"count\":1}],"
      "\"view_cols\":8,\"view_rows\":6}";
  const char* kSceneGoodBig =
      "{\"name\":\"s\",\"seed\":7,\"cols\":8,\"rows\":6,\"tile\":32,"
      "\"terrain\":[1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,"
      "1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1],"
      "\"hero_def\":\"AH00_.def\",\"hero\":{\"name\":\"h\",\"def\":\"AH00_.def\",\"x\":1,\"y\":1},"
      "\"stacks\":[{\"name\":\"Pegasi\",\"creature\":\"pegasus\",\"def\":\"CPEGAS.def\",\"big\":true,\"x\":2,\"y\":1,\"count\":1}],"
      "\"view_cols\":8,\"view_rows\":6}";
  vpSetBigTruth(&truth);
  VpScene bigBad, bigGood;
  std::string eb1, eb2, eb3, eb4;
  bool bigBadOk = vpSceneParse(kSceneBadBig, bigBad, &eb1);     // must be refused
  bool bigBadErr = eb1.find("doubleWide") != std::string::npos;
  bool bigGoodOk = vpSceneParse(kSceneGoodBig, bigGood, &eb2);  // must pass
  // Pegasi big=false -> refused
  std::string pegBad = std::string(kSceneGoodBig);
  size_t bp = pegBad.find("\"big\":true");
  pegBad.replace(bp, 10, "\"big\":false");
  VpScene pegS;
  bool pegBadOk = vpSceneParse(pegBad, pegS, &eb3);
  bool pegBadErr = eb3.find("doubleWide") != std::string::npos;
  vpSetBigTruth(nullptr);
  bool truthCheck = truthOk && !bigBadOk && bigBadErr && bigGoodOk && !pegBadOk && pegBadErr;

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
  std::printf("hero=%d/%d unit=%d/%d big=%d/%d png=%d:%s gif=%d:%s ev=%zu:%s place=%d truth=%d\n",
              hn, hd, un, ud, bn, bd, pngOk ? 1 : 0, psha.substr(0, 16).c_str(), gifOk ? 1 : 0,
              gsha.substr(0, 16).c_str(), ev.size(), evs.c_str(), placeOk ? 1 : 0, truthCheck ? 1 : 0);
  return 0;
}
