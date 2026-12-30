// vcres/viewport.hpp — VC C3 clean-room C++ unified-viewport renderer.
//
// One window shows the strategic map (terrain tiles + hero on 1 cell + 7 army
// stacks on strategic free cells) and the battle action with the SAME camera:
// the window size in tiles IS the tactical size; an integer smoothstep pan
// slides the camera. Sprites are anchored by the effective-pixel centre of
// their DEF frame rect (Left,Top,W,H) onto the centre of their own highlighted
// cell (NOT the full-canvas bottom-centre anchor). The hero is scaled from
// its native aspect so its rendered height is >= 80% of one cell (>= 26 px
// when the cell is <= 32 px).
//
// All geometry (scale, pan, placement) uses integer arithmetic only so the
// rendered bytes are bit-identical between g++ and ftlc.
// Zero third-party dependencies: only the C++ standard library, plus the
// existing vcres decoders (vcres/h3res.hpp, vcres/sha256.hpp).
#ifndef VCRES_VIEWPORT_HPP
#define VCRES_VIEWPORT_HPP

#include <array>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "vcres/h3res.hpp"

namespace vcres {

// ------------------------------------------------------------------- scene

struct VpStack {
  std::string name;
  std::string creature;
  std::string def;
  std::vector<std::string> groups;
  bool big = false;
  int x = 0;
  int y = 0;
  int count = 0;
};

struct VpHero {
  std::string name;
  std::string def;
  int x = 0;
  int y = 0;
};

struct VpEvent {
  std::string kind;
  int actor = -1;
  int target = -1;
  int frames = 0;
};

struct VpScene {
  std::string name;
  int seed = 0;
  int cols = 0;
  int rows = 0;
  int viewCols = 0;
  int viewRows = 0;
  int tile = 32;
  std::vector<int> terrain;
  std::vector<int> blocked;
  std::string heroDef;
  VpHero hero;
  std::vector<VpStack> stacks;
  std::vector<VpEvent> events;

  int tileAt(int x, int y) const;
  bool blockedAt(int x, int y) const;
  int cells() const;
  std::vector<std::pair<int, int>> footprint(int stackIdx) const;
};

bool vpSceneParse(const std::string& jsonText, VpScene& out, std::string* err);
bool vpSceneLoad(const std::string& path, VpScene& out, std::string* err);

// VpBigTruth maps a lowercase creature key or normalized name to the VCMI
// doubleWide flag (internal/qb/creatures.json double_wide — the truth source).
struct VpBigTruth {
  std::vector<std::pair<std::string, bool>> rows;  // (key, doubleWide)
  bool has(const std::string& creature, bool* out) const;
};

// vpBigTruthParse reads a creatures.json blob's key/name -> double_wide.
bool vpBigTruthParse(const std::string& jsonText, VpBigTruth& out, std::string* err);
bool vpBigTruthLoad(const std::string& path, VpBigTruth& out, std::string* err);

// vpSceneCheckBig enforces that every stack that names a creature carries the
// SAME big flag as the truth source (big == doubleWide). Called by
// vpSceneParse when a truth is supplied via vpSetBigTruth; also callable
// directly. A mismatch is a hard refusal: the renderer must not draw a scene
// whose footprint disagrees with the creature's true size.
bool vpSceneCheckBig(const VpScene& sc, const VpBigTruth& truth, std::string* err);

// vpSetBigTruth installs the truth used by vpSceneParse/vpSceneLoad for the
// big == doubleWide consistency check. Until one is set (or if the check is
// disabled), parse does not run the check — the CLI always sets it and
// refuses renders on mismatch.
void vpSetBigTruth(const VpBigTruth* truth);

// ------------------------------------------------------------------- image

// RgbImage is a packed RGB (3 bytes per pixel) frame, row-major.
struct RgbImage {
  int w = 0;
  int h = 0;
  std::vector<uint8_t> pix;
  void init(int width, int height, uint8_t r, uint8_t g, uint8_t b);
};

// ---------------------------------------------------------------- archives

struct VpAssets {
  std::vector<uint8_t> spriteData;
  std::vector<uint8_t> bitmapData;
  std::vector<LodEntry> spriteEntries;
  std::vector<LodEntry> bitmapEntries;
  // parsed-DEF cache (lowercase name -> parsed file), mutable for const read
  mutable std::vector<std::pair<std::string, DefFile>> defCache;

  // palette (H3bitmap.lod game.pal, RIFF PAL) + one decoded PCX (H3bitmap.lod),
  // read so the C3 renderer exercises all four decoders (LOD/PAL/DEF/PCX).
  Palette pal;
  std::string palName, palSha;
  std::string pcxName, pcxSha;
  int pcxW = 0, pcxH = 0, pcxBpp = 0;

  bool open(const std::string& lodDir, std::string* err);
  // readDef returns a pointer to the cached parsed DEF (nullptr on error).
  const DefFile* readDef(const std::string& name, std::string* err) const;
};

// ------------------------------------------------------------------ camera

struct VpViewport {
  int cols = 0;
  int rows = 0;
  int tile = 32;
  int width() const { return cols * tile; }
  int height() const { return rows * tile; }
};

// vpPanPx returns the integer smoothstep camera origin (pixel space) at step
// i of n between two tile-space corners (x0px..x1px, y0px..y1px).
// s = i^2 * (3*(n-1) - 2*i) / (n-1)^3, computed in 64-bit integers.
void vpPanPx(int x0px, int y0px, int x1px, int y1px, int i, int n, int* x, int* y);

// --------------------------------------------------------------- placement

// Placement is one drawn sprite: its drawn opaque-pixel rectangle and the
// highlighted cell rectangle it was anchored to (all screen pixel coords,
// x1/y1 exclusive).
struct Placement {
  std::string name;  // "hero" or stack name
  bool hero = false;
  bool big = false;
  int cellX0 = 0, cellY0 = 0, cellX1 = 0, cellY1 = 0;
  int effX0 = 0, effY0 = 0, effX1 = 0, effY1 = 0;  // drawn opaque bbox (x1,y1 exclusive)
  int opaque = 0;
  int srcEffW = 0, srcEffH = 0;  // effective pixel bbox in source px
  int scaleNum = 1, scaleDen = 1;
  long long centreX2 = 0, centreY2 = 0;  // 2 * effective-pixel centre, screen px
  bool centreIn = false;
};

struct VpFrame {
  RgbImage img;
  std::vector<Placement> placements;
  std::string kind;  // active animation role
  int actor = -1;
  int frame = 0;
  int viewX = 0, viewY = 0;  // camera pixel origin
};

// VpRenderOptions control one frame.
struct VpRenderOptions {
  std::string activeKind;  // "standing","attack","hit","move","death"
  int actor = -1;
  int animFrame = 0;
  bool overlay = true;
};

// vpHeroScale returns the uniform hero scale (num/den): native aspect, the
// rendered effective height is >= 80% of one cell (>= 26 px for a 32 px cell)
// and the width fits the cell.
void vpHeroScale(int cellPx, int effW, int effH, int* num, int* den);

// vpUnitScale returns the uniform battle-sprite scale (num/den): the effective
// pixel height fits the unit footprint (1 cell small, 1.5 cells big) and stays
// >= 60% of the cell height.
void vpUnitScale(int cellPx, bool big, int effW, int effH, int* num, int* den);

// vpRender renders one frame at camera origin (vx, vy) in strategic pixel
// coordinates.
bool vpRender(const VpAssets& assets, const VpScene& sc, VpViewport vp, int vx, int vy,
              const VpRenderOptions& opt, VpFrame& out, std::string* err);

// vpCheckPlacements returns true when every placement's effective-pixel centre
// lies inside its own footprint rectangle and the hero height rule holds.
bool vpCheckPlacements(const VpFrame& f, int cellPx, std::string* why);

// ------------------------------------------------------------------ output

// vpWritePNG writes an RGB PNG (clean-room deflate: fixed Huffman + LZ77),
// returns the sha256 hex of the file bytes.
bool vpWritePNG(const std::string& path, const RgbImage& img, std::string* shaOut, std::string* err);

// GifFrame is one RGB frame with a delay in centiseconds.
struct GifFrame {
  RgbImage img;
  int delayCs = 8;
};

// vpWriteGIF writes an animated GIF (fixed 6x6x6 + grey palette, LZW),
// returns the sha256 hex of the file bytes.
bool vpWriteGIF(const std::string& path, const std::vector<GifFrame>& frames, std::string* shaOut,
                std::string* err);

// ------------------------------------------------------------- default beats

// vpDefaultEvents mirrors the deterministic Go battle.DefaultEvents script:
// per stack one attack (6 f) + target hit (4 f), then one move per stack (6 f)
// and a final death (6 f); rotation = seed % n.
std::vector<VpEvent> vpDefaultEvents(int n, int seed);

}  // namespace vcres

#endif  // VCRES_VIEWPORT_HPP
