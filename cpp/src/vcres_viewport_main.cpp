// vcres_viewport_main.cpp — VC C3 CLI: C++ clean-room unified viewport demo.
//
// Usage:
//   vcres_viewport --lod DIR --scene FILE --out DIR [--frames N] [--gif PATH]
//                  [--manifest PATH] [--assert-report PATH] [--no-pan]
//                  [--no-overlay] [--scale-tag N]
//
// Renders PNG frames (frame-0000.png …), writes manifest.json (per-frame
// camera coords, per-sprite placement + sha256, overall digest) and a
// placement assertion report (每帧每兵 + 英雄 centreIn=true). Prints one
// summary line for the one-command rerun.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "vcres/sha256.hpp"
#include "vcres/viewport.hpp"

using namespace vcres;

namespace {

struct Beat {
  std::string kind;
  int actor = -1;
  int frame = 0;
};

bool makeDir(const std::string& path) {
  std::error_code ec;
  std::filesystem::create_directories(path, ec);
  return !ec;
}

std::string fmt4(long long v, int den) {
  // v/den with 4 decimals, deterministic
  bool neg = v < 0;
  if (neg) v = -v;
  long long whole = v / den;
  long long frac = (v % den) * 10000 / den;
  char buf[64];
  std::snprintf(buf, sizeof buf, "%s%lld.%04lld", neg ? "-" : "", whole, frac);
  return buf;
}

std::string jsonEscape(const std::string& s) {
  std::string o;
  for (char c : s) {
    if (c == '"' || c == '\\') o.push_back('\\');
    o.push_back(c);
  }
  return o;
}

}  // namespace

int main(int argc, char** argv) {
  std::string lodDir, scenePath, outDir, gifPath, manifestPath, assertPath, creaturesPath;
  int frames = 45;
  bool pan = true;
  bool overlay = true;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    auto next = [&]() -> std::string {
      if (i + 1 < argc) return argv[++i];
      return "";
    };
    if (a == "--lod") lodDir = next();
    else if (a == "--scene") scenePath = next();
    else if (a == "--out") outDir = next();
    else if (a == "--frames") frames = std::atoi(next().c_str());
    else if (a == "--gif") gifPath = next();
    else if (a == "--manifest") manifestPath = next();
    else if (a == "--assert-report") assertPath = next();
    else if (a == "--creatures") creaturesPath = next();
    else if (a == "--no-pan") pan = false;
    else if (a == "--no-overlay") overlay = false;
  }
  if (lodDir.empty() || scenePath.empty() || outDir.empty()) {
    std::fprintf(stderr, "usage: vcres_viewport --lod DIR --scene FILE --out DIR [--frames N] [--gif PATH]\n");
    return 2;
  }
  VpAssets assets;
  std::string err;
  if (!assets.open(lodDir, &err)) {
    std::fprintf(stderr, "vcres_viewport: %s\n", err.c_str());
    return 1;
  }
  // C4: the VCMI doubleWide truth source (internal/qb/creatures.json,
  // double_wide) is required so a scene whose big flag disagrees with the
  // creature's true size is REFUSED (no render). --creatures or VC_CREATURES.
  if (creaturesPath.empty()) {
    const char* env = std::getenv("VC_CREATURES");
    if (env) creaturesPath = env;
  }
  VpBigTruth truth;
  if (!creaturesPath.empty()) {
    if (!vpBigTruthLoad(creaturesPath, truth, &err)) {
      std::fprintf(stderr, "vcres_viewport: %s\n", err.c_str());
      return 1;
    }
    vpSetBigTruth(&truth);
  }
  VpScene sc;
  if (!vpSceneLoad(scenePath, sc, &err)) {
    std::fprintf(stderr, "vcres_viewport: %s\n", err.c_str());
    return 1;
  }
  if (creaturesPath.empty()) {
    for (const auto& st : sc.stacks) {
      if (st.creature.empty()) continue;
      std::fprintf(stderr, "vcres_viewport: big truth unavailable (pass --creatures internal/qb/creatures.json or set VC_CREATURES)\n");
      return 1;
    }
  }
  if (!makeDir(outDir)) {
    std::fprintf(stderr, "vcres_viewport: cannot create %s\n", outDir.c_str());
    return 1;
  }

  // beat script: each event occupies Frames beats, one standing beat between.
  std::vector<VpEvent> events = sc.events;
  if (events.empty()) events = vpDefaultEvents(int(sc.stacks.size()), sc.seed);
  std::vector<Beat> script;
  for (const auto& ev : events) {
    int nf = ev.frames > 0 ? ev.frames : 1;
    for (int f = 0; f < nf; f++) script.push_back(Beat{ev.kind, ev.actor, f});
    script.push_back(Beat{"standing", -1, 0});
  }
  if (script.empty()) script.push_back(Beat{"standing", -1, 0});
  int beats = frames;
  if (beats > int(script.size())) beats = int(script.size());
  if (beats < 1) beats = 1;

  VpViewport vp;
  vp.cols = sc.viewCols;
  vp.rows = sc.viewRows;
  vp.tile = sc.tile;
  // window A: hero-centred, clamped inside the region (tiles).
  int ax = sc.hero.x - vp.cols / 2;
  int ay = sc.hero.y - vp.rows / 2;
  if (ax < 0) ax = 0;
  if (ay < 0) ay = 0;
  if (ax + vp.cols > sc.cols) ax = sc.cols - vp.cols;
  if (ay + vp.rows > sc.rows) ay = sc.rows - vp.rows;
  if (ax < 0) ax = 0;
  if (ay < 0) ay = 0;
  int x0px = ax * vp.tile, y0px = ay * vp.tile;
  int x1px = pan ? 0 : x0px;
  int y1px = pan ? 0 : y0px;

  struct FrameRec {
    std::string file;
    int beat = 0;
    std::string kind;
    int actor = -1;
    int frame = 0;
    int viewX = 0, viewY = 0;
    std::string viewXTiles, viewYTiles;
    std::string sha256;
    int placements = 0;
    int centreIn = 0;
  };
  std::vector<FrameRec> recs;
  std::vector<GifFrame> gframes;
  int assertTotal = 0, assertOk = 0;
  std::string assertFail;
  std::string detailed;
  int frameFailures = 0;

  for (int i = 0; i < beats; i++) {
    int vx = 0, vy = 0;
    vpPanPx(x0px, y0px, x1px, y1px, i, beats - 1, &vx, &vy);
    const Beat& b = script[size_t(i)];
    VpRenderOptions opt;
    opt.overlay = overlay;
    opt.actor = b.actor;
    opt.activeKind = b.actor >= 0 ? b.kind : "standing";
    opt.animFrame = b.frame;
    VpFrame fr;
    if (!vpRender(assets, sc, vp, vx, vy, opt, fr, &err)) {
      std::fprintf(stderr, "vcres_viewport: frame %d: %s\n", i, err.c_str());
      return 1;
    }
    int in = 0;
    for (const auto& p : fr.placements) {
      if (p.centreIn) in++;
      assertTotal++;
      if (p.centreIn) assertOk++;
      if (i == 0) {
        detailed += "<" + p.name + " hero=" + std::to_string(p.hero ? 1 : 0) + " big=" +
                    std::to_string(p.big ? 1 : 0) + " cell=[" + std::to_string(p.cellX0) + "," +
                    std::to_string(p.cellY0) + ".." + std::to_string(p.cellX1 - 1) + "," +
                    std::to_string(p.cellY1 - 1) + "] eff=[" + std::to_string(p.effX0) + "," +
                    std::to_string(p.effY0) + ".." + std::to_string(p.effX1 - 1) + "," +
                    std::to_string(p.effY1 - 1) + "] effH=" + std::to_string(p.effY1 - p.effY0) +
                    " srcEff=" + std::to_string(p.srcEffW) + "x" + std::to_string(p.srcEffH) +
                    " scale=" + std::to_string(p.scaleNum) + "/" + std::to_string(p.scaleDen) +
                    " centre2=(" + std::to_string(p.centreX2) + "," + std::to_string(p.centreY2) +
                    ") centreIn=" + std::to_string(p.centreIn ? 1 : 0) + ">\n";
      }
    }
    if (in != int(fr.placements.size()) || fr.placements.size() != 1 + sc.stacks.size()) {
      frameFailures++;
    }
    std::string why;
    if (!vpCheckPlacements(fr, vp.tile, &why) && assertFail.empty()) assertFail = why;

    char name[64];
    std::snprintf(name, sizeof name, "frame-%04d.png", i);
    std::string full = outDir + "/" + name;
    std::string sha;
    if (!vpWritePNG(full, fr.img, &sha, &err)) {
      std::fprintf(stderr, "vcres_viewport: %s\n", err.c_str());
      return 1;
    }
    FrameRec r;
    r.file = name;
    r.beat = i;
    r.kind = b.kind;
    r.actor = b.actor;
    r.frame = b.frame;
    r.viewX = vx;
    r.viewY = vy;
    r.viewXTiles = fmt4(vx, vp.tile);
    r.viewYTiles = fmt4(vy, vp.tile);
    r.sha256 = sha;
    r.placements = int(fr.placements.size());
    r.centreIn = in;
    recs.push_back(r);
    if (!gifPath.empty()) {
      GifFrame gf;
      gf.img = fr.img;
      gf.delayCs = 8;
      gframes.push_back(gf);
    }
  }

  // manifest with per-frame hashes + the overall deterministic digest (same
  // convention as cmd/vcdemo: digest of "<sha>  <file>\n" lines).
  std::string digestInput;
  for (const auto& r : recs) digestInput += r.sha256 + "  " + r.file + "\n";
  std::string overall = sha256Hex(digestInput);
  std::string man;
  man += "{\n";
  man += "  \"scene\": \"" + jsonEscape(sc.name) + "\",\n";
  man += "  \"seed\": " + std::to_string(sc.seed) + ",\n";
  man += "  \"viewport_wh\": \"" + std::to_string(vp.width()) + "x" + std::to_string(vp.height()) + "\",\n";
  man += "  \"viewport_tiles\": \"" + std::to_string(vp.cols) + "x" + std::to_string(vp.rows) + "\",\n";
  man += "  \"tile_px\": " + std::to_string(vp.tile) + ",\n";
  man += "  \"cells\": " + std::to_string(sc.cells()) + ",\n";
  man += "  \"stacks\": " + std::to_string(sc.stacks.size()) + ",\n";
  man += "  \"pal\": {\"name\": \"" + jsonEscape(assets.palName) + "\", \"sha256_32\": \"" +
         assets.palSha + "\"},\n";
  man += "  \"pcx\": {\"name\": \"" + jsonEscape(assets.pcxName) + "\", \"w\": " +
         std::to_string(assets.pcxW) + ", \"h\": " + std::to_string(assets.pcxH) + ", \"bpp\": " +
         std::to_string(assets.pcxBpp) + ", \"rgba_sha256_32\": \"" + assets.pcxSha + "\"},\n";
  man += "  \"frames\": [\n";
  for (size_t i = 0; i < recs.size(); i++) {
    const auto& r = recs[i];
    man += "    {\"file\": \"" + r.file + "\", \"beat\": " + std::to_string(r.beat) +
           ", \"kind\": \"" + r.kind + "\", \"actor\": " + std::to_string(r.actor) +
           ", \"frame\": " + std::to_string(r.frame) + ", \"view_x_px\": " + std::to_string(r.viewX) +
           ", \"view_y_px\": " + std::to_string(r.viewY) + ", \"view_x_tiles\": \"" + r.viewXTiles +
           "\", \"view_y_tiles\": \"" + r.viewYTiles + "\", \"sha256\": \"" + r.sha256 +
           "\", \"placements\": " + std::to_string(r.placements) +
           ", \"centre_in\": " + std::to_string(r.centreIn) + "}";
    if (i + 1 < recs.size()) man += ",";
    man += "\n";
  }
  man += "  ],\n";
  man += "  \"manifest_sha256\": \"" + overall + "\"\n";
  man += "}\n";
  if (manifestPath.empty()) manifestPath = outDir + "/manifest.json";
  {
    std::ofstream f(manifestPath, std::ios::binary);
    if (!f) {
      std::fprintf(stderr, "vcres_viewport: cannot write %s\n", manifestPath.c_str());
      return 1;
    }
    f.write(man.data(), std::streamsize(man.size()));
  }

  // assertion report
  std::string ar;
  ar += "placement assertion report (C++ viewport, scene " + sc.name + ")\n";
  ar += "frames=" + std::to_string(recs.size()) + " placements=" + std::to_string(assertTotal) +
        " centre_in=" + std::to_string(assertOk) + " frame_failures=" + std::to_string(frameFailures) +
        " expected_per_frame=" + std::to_string(1 + sc.stacks.size()) + "\n";
  ar += "frame0_placements:\n" + detailed;
  for (const auto& r : recs) {
    ar += r.file + " beat=" + std::to_string(r.beat) + " kind=" + r.kind + " actor=" + std::to_string(r.actor) +
          " view=(" + r.viewXTiles + "," + r.viewYTiles + ") centre_in=" + std::to_string(r.centreIn) + "/" +
          std::to_string(r.placements) + "\n";
  }
  if (!assertFail.empty()) ar += "FAIL: " + assertFail + "\n";
  if (!assertPath.empty()) {
    std::ofstream f(assertPath, std::ios::binary);
    f.write(ar.data(), std::streamsize(ar.size()));
  }

  if (!gifPath.empty()) {
    std::string gsha;
    if (!vpWriteGIF(gifPath, gframes, &gsha, &err)) {
      std::fprintf(stderr, "vcres_viewport: %s\n", err.c_str());
      return 1;
    }
    std::printf("animated gif -> %s (%zu frames, sha256 %s)\n", gifPath.c_str(), gframes.size(), gsha.c_str());
  }
  std::printf("rendered %zu frames -> %s\n", recs.size(), outDir.c_str());
  std::printf("manifest sha256: %s\n", overall.c_str());
  std::printf("viewport: %dx%d px (%dx%d tiles of %d px), strategic cells=%d (hero 1 + stacks %zu)\n",
              vp.width(), vp.height(), vp.cols, vp.rows, vp.tile, sc.cells(), sc.stacks.size());
  std::printf("placement assert: %d/%d centre_in, frames=%zu, per-frame expected=%zu, frame_failures=%d\n",
              assertOk, assertTotal, recs.size(), sc.stacks.size() + 1, frameFailures);
  if (assertOk != assertTotal || frameFailures != 0) {
    std::fprintf(stderr, "vcres_viewport: placement assertion FAILED: %s\n", assertFail.c_str());
    return 1;
  }
  return 0;
}
