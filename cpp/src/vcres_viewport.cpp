// vcres_viewport.cpp — VC C3 clean-room C++ unified-viewport renderer:
// scene JSON reader, LOD archives, integer smoothstep pan, placement maths,
// palette-indexed sprite blitting, PNG (fixed-Huffman deflate + CRC32) and
// animated GIF (LZW) writers. Zero third-party dependencies.
#include "vcres/viewport.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <fstream>

#include "vcqb/json.hpp"
#include "vcres/sha256.hpp"

namespace vcres {

namespace {

bool readFileBytes(const std::string& path, std::vector<uint8_t>& out) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  f.seekg(0, std::ios::end);
  std::streamoff n = f.tellg();
  if (n < 0) return false;
  f.seekg(0, std::ios::beg);
  out.resize(size_t(n));
  if (n > 0) f.read(reinterpret_cast<char*>(out.data()), n);
  return bool(f) || f.eof();
}

bool writeFileBytes(const std::string& path, const std::vector<uint8_t>& b) {
  std::ofstream f(path, std::ios::binary);
  if (!f) return false;
  if (!b.empty()) f.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
  return bool(f);
}

long long floorDiv(long long a, long long b) {
  long long q = a / b;
  if ((a % b != 0) && ((a < 0) != (b < 0))) q -= 1;
  return q;
}

}  // namespace

// ------------------------------------------------------------------- scene

int VpScene::tileAt(int x, int y) const {
  if (x < 0 || y < 0 || x >= cols || y >= rows || int(terrain.size()) != cols * rows) return 0;
  return terrain[size_t(y * cols + x)];
}

bool VpScene::blockedAt(int x, int y) const {
  if (x < 0 || y < 0 || x >= cols || y >= rows) return true;
  if (tileAt(x, y) == 2) return true;  // TerrainWater
  if (int(blocked.size()) == cols * rows) return blocked[size_t(y * cols + x)] != 0;
  return false;
}

int VpScene::cells() const {
  int n = 1;
  for (const auto& s : stacks) n += s.big ? 2 : 1;
  return n;
}

std::vector<std::pair<int, int>> VpScene::footprint(int stackIdx) const {
  std::vector<std::pair<int, int>> out;
  if (stackIdx < 0 || stackIdx >= int(stacks.size())) return out;
  const VpStack& st = stacks[size_t(stackIdx)];
  out.push_back(std::make_pair(st.x, st.y));
  if (st.big) out.push_back(std::make_pair(st.x + 1, st.y));
  return out;
}

namespace {

int jint(const vcqb::Json* j, int dflt) {
  if (!j || j->type != vcqb::Json::Number) return dflt;
  return int(j->asInt());
}

std::string jstr(const vcqb::Json* j, const std::string& dflt) {
  if (!j || j->type != vcqb::Json::String) return dflt;
  return j->text;
}

}  // namespace

static const VpBigTruth* gBigTruth = nullptr;

bool vpSceneParse(const std::string& jsonText, VpScene& out, std::string* err) {
  try {
    vcqb::Json root = vcqb::parseJson(jsonText);
    if (!root.isObject()) {
      if (err) *err = "scene: root is not an object";
      return false;
    }
    VpScene s;
    s.name = jstr(root.find("name"), "");
    s.seed = jint(root.find("seed"), 0);
    s.cols = jint(root.find("cols"), 0);
    s.rows = jint(root.find("rows"), 0);
    s.tile = jint(root.find("tile"), 32);
    s.viewCols = jint(root.find("view_cols"), 0);
    s.viewRows = jint(root.find("view_rows"), 0);
    if (const auto* t = root.find("terrain")) {
      if (t->isArray()) {
        for (const auto& v : t->arr) s.terrain.push_back(jint(&v, 0));
      }
    }
    if (const auto* b = root.find("blocked")) {
      if (b->isArray()) {
        for (const auto& v : b->arr) s.blocked.push_back(jint(&v, 0));
      }
    }
    s.heroDef = jstr(root.find("hero_def"), "");
    if (const auto* h = root.find("hero")) {
      if (h->isObject()) {
        s.hero.name = jstr(h->find("name"), "");
        s.hero.def = jstr(h->find("def"), "");
        s.hero.x = jint(h->find("x"), 0);
        s.hero.y = jint(h->find("y"), 0);
      }
    }
    if (const auto* st = root.find("stacks")) {
      if (st->isArray()) {
        for (const auto& e : st->arr) {
          if (!e.isObject()) continue;
          VpStack ks;
          ks.name = jstr(e.find("name"), "");
          ks.creature = jstr(e.find("creature"), "");
          ks.def = jstr(e.find("def"), "");
          ks.x = jint(e.find("x"), 0);
          ks.y = jint(e.find("y"), 0);
          ks.count = jint(e.find("count"), 0);
          if (const auto* g = e.find("groups")) {
            if (g->isArray()) {
              for (const auto& n : g->arr) ks.groups.push_back(jstr(&n, ""));
            }
          }
          if (const auto* b = e.find("big")) {
            if (b->type == vcqb::Json::Bool) ks.big = b->b;
          }
          s.stacks.push_back(ks);
        }
      }
    }
    if (const auto* ev = root.find("events")) {
      if (ev->isArray()) {
        for (const auto& e : ev->arr) {
          if (!e.isObject()) continue;
          VpEvent k;
          k.kind = jstr(e.find("kind"), "");
          k.actor = jint(e.find("actor"), -1);
          k.target = jint(e.find("target"), -1);
          k.frames = jint(e.find("frames"), 0);
          s.events.push_back(k);
        }
      }
    }
    // validation: mirror internal/scene Validate (error strings are Go-shaped)
    if (s.cols < 1 || s.rows < 1) {
      if (err) *err = "scene: bad region";
      return false;
    }
    if (s.tile < 1) s.tile = 32;
    if (s.viewCols <= 0) s.viewCols = s.cols;
    if (s.viewRows <= 0) s.viewRows = s.rows;
    if (s.viewCols > s.cols || s.viewRows > s.rows) {
      if (err) *err = "scene: viewport exceeds region";
      return false;
    }
    if (int(s.terrain.size()) != s.cols * s.rows) {
      if (err) *err = "scene: terrain length != cols*rows";
      return false;
    }
    if (int(s.stacks.size()) > 7) {
      if (err) *err = "scene: more than 7 stacks";
      return false;
    }
    if (s.hero.def.empty()) s.hero.def = s.heroDef;
    if (s.blockedAt(s.hero.x, s.hero.y)) {
      if (err) *err = "scene: hero cell is blocked";
      return false;
    }
    // overlap check
    std::vector<std::pair<int, int>> occ;
    occ.push_back(std::make_pair(s.hero.x, s.hero.y));
    for (size_t i = 0; i < s.stacks.size(); i++) {
      const VpStack& st = s.stacks[i];
      std::vector<std::pair<int, int>> cells;
      cells.push_back(std::make_pair(st.x, st.y));
      if (st.big) cells.push_back(std::make_pair(st.x + 1, st.y));
      for (const auto& c : cells) {
        if (s.blockedAt(c.first, c.second)) {
          if (err) *err = "scene: stack cell is blocked";
          return false;
        }
        for (const auto& o : occ) {
          if (o == c) {
            if (err) *err = "scene: stack overlaps another unit or the hero";
            return false;
          }
        }
        occ.push_back(c);
      }
    }
    if (s.cells() > 15) {
      if (err) *err = "scene: more than 15 strategic cells";
      return false;
    }
    if (gBigTruth != nullptr) {
      std::string berr;
      if (!vpSceneCheckBig(s, *gBigTruth, &berr)) {
        if (err) *err = berr;
        return false;
      }
    }
    out = s;
    return true;
  } catch (const std::exception& ex) {
    if (err) *err = std::string("scene: ") + ex.what();
    return false;
  }
}

bool vpSceneLoad(const std::string& path, VpScene& out, std::string* err) {
  std::vector<uint8_t> b;
  if (!readFileBytes(path, b)) {
    if (err) *err = "scene: cannot read " + path;
    return false;
  }
  std::string s(reinterpret_cast<const char*>(b.data()), b.size());
  return vpSceneParse(s, out, err);
}

// ------------------------------------------------------------- big truth

namespace {

// normalizeCreatureKey lowercases and strips spaces/underscores so "Mage",
// "mage" and "M_AGE" all match the same row (mirrors Go ByNameOrID).
std::string normalizeCreatureKey(const std::string& s) {
  std::string out;
  for (char c : s) {
    if (c == ' ' || c == '_') continue;
    out.push_back(char(std::tolower(static_cast<unsigned char>(c))));
  }
  return out;
}

}  // namespace

void vpSetBigTruth(const VpBigTruth* truth) { gBigTruth = truth; }

bool VpBigTruth::has(const std::string& creature, bool* out) const {
  std::string n = normalizeCreatureKey(creature);
  for (const auto& r : rows) {
    if (r.first == n) {
      if (out) *out = r.second;
      return true;
    }
  }
  return false;
}

bool vpBigTruthParse(const std::string& jsonText, VpBigTruth& out, std::string* err) {
  try {
    vcqb::Json root = vcqb::parseJson(jsonText);
    if (!root.isObject()) {
      if (err) *err = "creatures: root is not an object";
      return false;
    }
    VpBigTruth t;
    for (const auto& kv : root.obj) {
      if (!kv.second.isObject()) continue;
      const vcqb::Json* key = kv.second.find("key");
      const vcqb::Json* name = kv.second.find("name");
      const vcqb::Json* dw = kv.second.find("double_wide");
      bool val = dw && dw->type == vcqb::Json::Bool && dw->b;
      if (key && key->type == vcqb::Json::String && !key->text.empty()) {
        t.rows.push_back(std::make_pair(normalizeCreatureKey(key->text), val));
      }
      if (name && name->type == vcqb::Json::String && !name->text.empty()) {
        t.rows.push_back(std::make_pair(normalizeCreatureKey(name->text), val));
      }
    }
    out = t;
    return true;
  } catch (const std::exception& ex) {
    if (err) *err = std::string("creatures: ") + ex.what();
    return false;
  }
}

bool vpBigTruthLoad(const std::string& path, VpBigTruth& out, std::string* err) {
  std::vector<uint8_t> b;
  if (!readFileBytes(path, b)) {
    if (err) *err = "creatures: cannot read " + path;
    return false;
  }
  std::string s(reinterpret_cast<const char*>(b.data()), b.size());
  return vpBigTruthParse(s, out, err);
}

bool vpSceneCheckBig(const VpScene& sc, const VpBigTruth& truth, std::string* err) {
  for (size_t i = 0; i < sc.stacks.size(); i++) {
    const VpStack& st = sc.stacks[i];
    if (st.creature.empty()) continue;
    bool dw = false;
    if (!truth.has(st.creature, &dw)) {
      if (err) *err = "scene: stack " + std::to_string(i) + " (" + st.name + "): unknown creature: " + st.creature;
      return false;
    }
    if (st.big != dw) {
      if (err) {
        *err = "scene: stack " + std::to_string(i) + " (" + st.name + "): big=" +
               (st.big ? "true" : "false") + " but truth doubleWide(" + st.creature + ")=" +
               (dw ? "true" : "false");
      }
      return false;
    }
  }
  return true;
}

// ------------------------------------------------------------------- image

void RgbImage::init(int width, int height, uint8_t r, uint8_t g, uint8_t b) {
  w = width;
  h = height;
  pix.assign(size_t(width >= 0 ? width : 0) * size_t(height >= 0 ? height : 0) * 3, 0);
  for (size_t i = 0; i + 2 < pix.size(); i += 3) {
    pix[i] = r;
    pix[i + 1] = g;
    pix[i + 2] = b;
  }
}

// ---------------------------------------------------------------- archives

bool VpAssets::open(const std::string& lodDir, std::string* err) {
  if (!readFileBytes(lodDir + "/H3sprite.lod", spriteData)) {
    if (err) *err = "assets: cannot read " + lodDir + "/H3sprite.lod";
    return false;
  }
  if (!readFileBytes(lodDir + "/H3bitmap.lod", bitmapData)) {
    if (err) *err = "assets: cannot read " + lodDir + "/H3bitmap.lod";
    return false;
  }
  std::string e;
  if (!lodParse(spriteData.data(), spriteData.size(), spriteEntries, &e)) {
    if (err) *err = "assets: sprite lod: " + e;
    return false;
  }
  if (!lodParse(bitmapData.data(), bitmapData.size(), bitmapEntries, &e)) {
    if (err) *err = "assets: bitmap lod: " + e;
    return false;
  }
  // PAL: game.pal (RIFF PAL) from the bitmap LOD — the H3 shared palette.
  {
    LodEntry pe;
    if (lodFind(bitmapEntries, "game.pal", &pe)) {
      std::vector<uint8_t> raw;
      if (lodReadEntry(bitmapData, pe, raw, &e)) {
        Palette p;
        if (palParseRIFF(raw.data(), raw.size(), p, &e)) {
          pal = p;
          palName = pe.name;
          palSha = sha256Hex(raw).substr(0, 32);
        }
      }
    }
  }
  // PCX: one decoded 8bpp PCX from the bitmap LOD (decode contract + hash;
  // the C3 viewport draws terrain/DEF sprites, the PCX is a read-check).
  {
    LodEntry xe;
    if (lodFind(bitmapEntries, "ADOPBPNL.PCX", &xe)) {
      std::vector<uint8_t> raw;
      if (lodReadEntry(bitmapData, xe, raw, &e)) {
        PcxImage im;
        if (pcxParse(raw.data(), raw.size(), im, &e)) {
          pcxName = xe.name;
          pcxW = im.w;
          pcxH = im.h;
          pcxBpp = im.bpp;
          std::vector<uint8_t> rgba = pcxRGBA(im, true);
          pcxSha = sha256Hex(rgba).substr(0, 32);
        }
      }
    }
  }
  return true;
}

const DefFile* VpAssets::readDef(const std::string& name, std::string* err) const {
  std::string key = name;
  for (char& c : key) c = char(std::tolower(static_cast<unsigned char>(c)));
  for (const auto& kv : defCache) {
    if (kv.first == key) return &kv.second;
  }
  LodEntry e;
  if (!lodFind(spriteEntries, name, &e)) {
    if (err) *err = "assets: def not found: " + name;
    return nullptr;
  }
  std::vector<uint8_t> raw;
  std::string e2;
  if (!lodReadEntry(spriteData, e, raw, &e2)) {
    if (err) *err = "assets: " + name + ": " + e2;
    return nullptr;
  }
  DefFile d;
  if (!defParse(raw.data(), raw.size(), d, &e2)) {
    if (err) *err = "assets: " + name + ": " + e2;
    return nullptr;
  }
  defCache.push_back(std::make_pair(key, std::move(d)));
  return &defCache.back().second;
}

// ------------------------------------------------------------------ camera

void vpPanPx(int x0px, int y0px, int x1px, int y1px, int i, int n, int* x, int* y) {
  if (n <= 1) {
    *x = x0px;
    *y = y0px;
    return;
  }
  long long m = n - 1;
  long long t = i;
  long long num = t * t * (3 * m - 2 * t);  // smoothstep t^2 (3m - 2t)
  long long den = m * m * m;
  long long dx = (long long)x1px - (long long)x0px;
  long long dy = (long long)y1px - (long long)y0px;
  *x = int((long long)x0px + floorDiv(dx * num, den));
  *y = int((long long)y0px + floorDiv(dy * num, den));
}

// --------------------------------------------------------------- placement

void vpHeroScale(int cellPx, int effW, int effH, int* num, int* den) {
  // minimum rendered effective height: >= 80% of the cell, and >= 26 px when
  // the cell is <= 32 px (the hard assertion). Uniform, native aspect; the
  // width is limited to 3/2 cell so the hero never dwarfs its neighbours.
  long long minH = ((long long)cellPx * 4 + 4) / 5;
  if (cellPx <= 32 && minH < 26) minH = 26;
  int d = effH > 0 ? effH : 1;
  long long n = minH;
  if (effW > 0) {
    long long maxN = (long long)d * ((long long)cellPx * 3 / 2) / effW;
    if (maxN < 1) maxN = 1;
    if (n > maxN) n = maxN;
  }
  if (n < 1) n = 1;
  *num = int(n);
  *den = d;
}

// vpUnitScale returns the uniform scale (num/den) for a battle sprite so its
// effective pixel height fits the unit's footprint height (one cell for small
// units, 1.5 cells for big ones) with a minimum of 60% of the cell height.
void vpUnitScale(int cellPx, bool big, int effW, int effH, int* num, int* den) {
  // Fit the effective pixel bbox inside the footprint (small 1 cell, big 2
  // cells wide x 1 cell tall) with a margin, WITHOUT ever distorting the
  // aspect (uniform scale). Height is the binding dimension: target is 100%
  // of the cell height for small units and 150% for big units, clamped so the
  // width stays inside the footprint width.
  int target = big ? (cellPx * 3) / 2 : cellPx;
  if (target < 1) target = 1;
  int spanPx = big ? cellPx * 2 : cellPx;
  int d = effH > 0 ? effH : 1;
  long long n = target;
  if (effW > 0) {
    long long maxN = (long long)d * spanPx / effW;
    if (maxN < 1) maxN = 1;
    if (n > maxN) n = maxN;
  }
  int minH = (cellPx * 3 + 4) / 5;
  if (minH < 1) minH = 1;
  long long minN = (long long)d * minH / effH;
  if (n < minN) n = minN;
  if (n < 1) n = 1;
  *num = int(n);
  *den = d;
}

namespace {

// A decoded-index sprite layer: palette-indexed frame + its palette + the
// frame's placement rect inside the full canvas.
struct Layer {
  DefFile def;
  DefFrameInfo info;
  std::vector<uint8_t> px;
};

uint8_t alphaOf(uint8_t idx) { return defAlpha(idx); }

// blitLayer draws a palette-indexed frame into dst. The frame's pixel rect
// (w x h) is scaled by scaleNum/scaleDen (uniform) and the drawn rect's
// top-left is (dstX, dstY), which the caller derived from the anchor. The
// scale is applied to the FRAME rect only; the full canvas margins never
// shift the anchor. Returns the drawn opaque bbox.
struct BlitResult {
  int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  bool any = false;
  int opaque = 0;
};

BlitResult blitScaled(RgbImage& dst, const Layer& L, int dstX, int dstY, int scaleNum, int scaleDen) {
  BlitResult r;
  int w = L.info.w, h = L.info.h;
  if (w <= 0 || h <= 0) return r;
  // drawn frame rect in dst pixels: [dstX, dstX + round(w*num/den))
  int dw = (w * scaleNum + scaleDen / 2) / scaleDen;
  int dh = (h * scaleNum + scaleDen / 2) / scaleDen;
  if (dw < 1) dw = 1;
  if (dh < 1) dh = 1;
  int minX = dst.w, minY = dst.h, maxX = -1, maxY = -1;
  for (int y = 0; y < dh; y++) {
    // nearest-neighbour at destination pixel centres: maps the whole
    // effective bbox onto the scaled rect (no empty rows at the edges).
    int sy = int(((long long)(2 * y + 1) * h) / (2LL * dh));
    if (sy < 0) sy = 0;
    if (sy >= h) sy = h - 1;
    int py = dstY + y;
    if (py < 0 || py >= dst.h) continue;
    for (int x = 0; x < dw; x++) {
      int sx = int(((long long)(2 * x + 1) * w) / (2LL * dw));
      if (sx < 0) sx = 0;
      if (sx >= w) sx = w - 1;
      int px = dstX + x;
      if (px < 0 || px >= dst.w) continue;
      uint8_t idx = L.px[size_t(sy) * size_t(w) + size_t(sx)];
      uint8_t a = alphaOf(idx);
      if (a == 0) continue;
      const auto& c = L.def.palette[size_t(idx)];
      uint8_t* p = &dst.pix[(size_t(py) * size_t(dst.w) + size_t(px)) * 3];
      if (a == 255) {
        p[0] = c[0];
        p[1] = c[1];
        p[2] = c[2];
      } else {
        // shadow index: partial black over the destination
        p[0] = uint8_t(uint32_t(p[0]) * (255u - uint32_t(a)) / 255u);
        p[1] = uint8_t(uint32_t(p[1]) * (255u - uint32_t(a)) / 255u);
        p[2] = uint8_t(uint32_t(p[2]) * (255u - uint32_t(a)) / 255u);
      }
      if (px < minX) minX = px;
      if (py < minY) minY = py;
      if (px > maxX) maxX = px;
      if (py > maxY) maxY = py;
      r.opaque++;
    }
  }
  if (maxX >= minX) {
    r.any = true;
    r.x0 = minX;
    r.y0 = minY;
    r.x1 = maxX + 1;
    r.y1 = maxY + 1;
  }
  return r;
}

// effBBox returns the opaque pixel bbox (in frame px) of a decoded frame.
struct Box {
  int x0 = 0, y0 = 0, x1 = 0, y1 = 0;  // x1/y1 exclusive
  int count = 0;
  bool any() const { return count > 0; }
  int w() const { return x1 - x0; }
  int h() const { return y1 - y0; }
  long long centreX2() const { return (long long)x0 + (long long)x1; }  // 2*centre
  long long centreY2() const { return (long long)y0 + (long long)y1; }
};

Box effBBox(const std::vector<uint8_t>& px, int w, int h) {
  Box b;
  int minX = w, minY = h, maxX = -1, maxY = -1;
  for (int y = 0; y < h; y++) {
    for (int x = 0; x < w; x++) {
      if (px[size_t(y) * size_t(w) + size_t(x)] == 0) continue;
      b.count++;
      if (x < minX) minX = x;
      if (y < minY) minY = y;
      if (x > maxX) maxX = x;
      if (y > maxY) maxY = y;
    }
  }
  if (maxX >= 0) {
    b.x0 = minX;
    b.y0 = minY;
    b.x1 = maxX + 1;
    b.y1 = maxY + 1;
  }
  return b;
}

const char* terrainDefName(int code) {
  switch (code) {
    case 0: return "DIRTTL.DEF";
    case 1: return "GRASTL.def";
    case 2: return "Watrtl.def";
    case 3: return "Subbtl.def";
    case 4: return "rocktl.def";
    case 5: return "Swmptl.DEF";
    case 6: return "Lavatl.def";
    case 7: return "sandtl.def";
    case 8: return "Snowtl.def";
    case 9: return "ROUGTL.def";
    default: return "DIRTTL.DEF";
  }
}

uint32_t fnv1a(uint32_t seed, int x, int y) {
  // deterministic tile-frame pick: same as Go's fnv32a(seed:x:y)
  char buf[64];
  std::snprintf(buf, sizeof buf, "%u:%d:%d", seed, x, y);
  uint32_t h = 2166136261u;
  for (const char* p = buf; *p; p++) {
    h ^= uint32_t(static_cast<unsigned char>(*p));
    h *= 16777619u;
  }
  return h;
}

// groupForRole resolves a stack's animation group id: the stack's own groups
// list (standing, move, attack, hit, death) wins, else the standard creature
// group table (0 move, 2 standing, 3 hit, 5 death, 12 attack).
int groupForRole(const DefFile& d, const VpStack& st, const std::string& kind) {
  if (!st.groups.empty()) {
    size_t role = 0;
    if (kind == "standing" || kind == "idle") role = 0;
    else if (kind == "move") role = 1;
    else if (kind == "attack" || kind == "shoot") role = 2;
    else if (kind == "hit") role = 3;
    else if (kind == "death") role = 4;
    if (role < st.groups.size()) {
      const std::string& g = st.groups[role];
      bool numeric = !g.empty();
      for (char c : g) {
        if (c < '0' || c > '9') numeric = false;
      }
      if (numeric) {
        int id = std::atoi(g.c_str());
        if (d.hasGroup(id)) return id;
      }
    }
  }
  int id = 2;
  if (kind == "move") id = 0;
  else if (kind == "hit") id = 3;
  else if (kind == "death") id = 5;
  else if (kind == "attack" || kind == "shoot") id = 12;
  if (d.hasGroup(id)) return id;
  if (d.hasGroup(2)) return 2;
  if (d.hasGroup(0)) return 0;
  if (!d.groups.empty()) return d.groups[0].id;
  return 0;
}

// drawBracket draws a 1-px four-corner highlight bracket (arm = 6 px or
// 1/4 of the rect side, whichever is smaller) instead of a full 2-px frame,
// so the outline never masks sprite pixels. Drawn UNDER the sprites (after
// terrain, before hero/stacks).
void drawBracket(RgbImage& img, int x0, int y0, int x1, int y1, uint8_t r, uint8_t g, uint8_t b) {
  auto put = [&](int x, int y) {
    if (x < 0 || y < 0 || x >= img.w || y >= img.h) return;
    uint8_t* p = &img.pix[(size_t(y) * size_t(img.w) + size_t(x)) * 3];
    p[0] = r;
    p[1] = g;
    p[2] = b;
  };
  int w = x1 - x0, h = y1 - y0;
  if (w < 4 || h < 4) return;
  int armX = w / 4;
  if (armX < 2) armX = 2;
  if (armX > 8) armX = 8;
  int armY = h / 4;
  if (armY < 2) armY = 2;
  if (armY > 8) armY = 8;
  for (int i = 0; i < armX; i++) {
    put(x0 + i, y0);
    put(x1 - 1 - i, y0);
    put(x0 + i, y1 - 1);
    put(x1 - 1 - i, y1 - 1);
  }
  for (int j = 0; j < armY; j++) {
    put(x0, y0 + j);
    put(x1 - 1, y0 + j);
    put(x0, y1 - 1 - j);
    put(x1 - 1, y1 - 1 - j);
  }
}

}  // namespace

bool vpRender(const VpAssets& assets, const VpScene& sc, VpViewport vp, int vx, int vy,
              const VpRenderOptions& opt, VpFrame& out, std::string* err) {
  if (vp.tile <= 0) vp.tile = sc.tile;
  VpFrame f;
  f.viewX = vx;
  f.viewY = vy;
  f.kind = opt.activeKind.empty() ? "standing" : opt.activeKind;
  f.actor = opt.actor;
  f.frame = opt.animFrame;
  f.img.init(vp.width(), vp.height(), 16, 16, 24);

  // --- terrain tiles (visible range)
  int x0 = int(floorDiv(vx, vp.tile));
  int y0 = int(floorDiv(vy, vp.tile));
  int x1 = int(floorDiv((long long)vx + vp.width(), vp.tile));
  int y1 = int(floorDiv((long long)vy + vp.height(), vp.tile));
  for (int y = y0; y <= y1; y++) {
    for (int x = x0; x <= x1; x++) {
      if (x < 0 || y < 0 || x >= sc.cols || y >= sc.rows) continue;
      int code = sc.tileAt(x, y);
      std::string e;
      const DefFile* tdp = assets.readDef(terrainDefName(code), &e);
      if (!tdp) tdp = assets.readDef("DIRTTL.DEF", &e);
      if (!tdp) {
        if (err) *err = "render: terrain: " + e;
        return false;
      }
      const DefFile& td = *tdp;
      if (!td.hasGroup(0) || td.groupFrames(0) == 0) continue;
      int n = td.groupFrames(0);
      int fi = int(fnv1a(uint32_t(sc.seed), x, y) % uint32_t(n));
      Layer L;
      L.def = td;
      if (!td.decodeFrame(0, fi, L.px, L.info, &e)) continue;
      // tile frames are 32x32 full canvas at (left,top)=(0,0): stretch the
      // drawn frame rect to exactly one cell (tile px).
      int dw = vp.tile, dh = vp.tile;
      if (L.info.w <= 0 || L.info.h <= 0) continue;
      // reuse blitScaled with a scale that maps w->dw (uniform is not needed
      // for tiles: draw direct).
      int dstX = x * vp.tile - vx;
      int dstY = y * vp.tile - vy;
      for (int py = 0; py < dh; py++) {
        int sy = int(((long long)(2 * py + 1) * L.info.h) / (2LL * dh));
        if (sy >= L.info.h) sy = L.info.h - 1;
        int yy = dstY + py;
        if (yy < 0 || yy >= f.img.h) continue;
        for (int px = 0; px < dw; px++) {
          int sx = int(((long long)(2 * px + 1) * L.info.w) / (2LL * dw));
          if (sx >= L.info.w) sx = L.info.w - 1;
          int xx = dstX + px;
          if (xx < 0 || xx >= f.img.w) continue;
          uint8_t idx = L.px[size_t(sy) * size_t(L.info.w) + size_t(sx)];
          if (idx == 0) continue;
          const auto& c = L.def.palette[size_t(idx)];
          uint8_t* p = &f.img.pix[(size_t(yy) * size_t(f.img.w) + size_t(xx)) * 3];
          p[0] = c[0];
          p[1] = c[1];
          p[2] = c[2];
        }
      }
    }
  }

  // --- hero: native aspect, effective height >= 0.8 cell (>= 26 px @32px),
  // frame-rect centre anchored on the hero cell's centre.
  // --- overlay: 1-px corner brackets UNDER the sprites (hero yellow, stacks
  // cyan) so the highlighted cell stays readable without masking sprite
  // pixels. (C4: was a 2-px frame drawn ON TOP of the sprites.)
  if (opt.overlay) {
    int hx0 = sc.hero.x * vp.tile - vx;
    int hy0 = sc.hero.y * vp.tile - vy;
    drawBracket(f.img, hx0, hy0, hx0 + vp.tile, hy0 + vp.tile, 255, 230, 0);
    for (const auto& st : sc.stacks) {
      int cX0 = st.x * vp.tile - vx;
      int cY0 = st.y * vp.tile - vy;
      if (st.big) {
        drawBracket(f.img, cX0, cY0, cX0 + 2 * vp.tile, cY0 + vp.tile, 0, 230, 255);
      } else {
        drawBracket(f.img, cX0, cY0, cX0 + vp.tile, cY0 + vp.tile, 0, 230, 255);
      }
    }
  }

  auto drawHero = [&]() -> bool {
    if (sc.hero.def.empty()) return true;
    std::string e;
    const DefFile* hdp = assets.readDef(sc.hero.def, &e);
    if (!hdp) {
      if (err) *err = "render: hero: " + e;
      return false;
    }
    const DefFile& hd = *hdp;
    if (!hd.hasGroup(0) || hd.groupFrames(0) == 0) return true;
    Layer L;
    L.def = hd;
    if (!hd.decodeFrame(0, 0, L.px, L.info, &e)) {
      if (err) *err = "render: hero frame: " + e;
      return false;
    }
    Box eb = effBBox(L.px, L.info.w, L.info.h);
    if (!eb.any()) return true;
    int cellPx = vp.tile;
    int num = 1, den = 1;
    vpHeroScale(cellPx, eb.w(), eb.h(), &num, &den);
    // cell rect (hero is 1 cell)
    int cX0 = sc.hero.x * vp.tile - vx;
    int cY0 = sc.hero.y * vp.tile - vy;
    int cX1 = cX0 + vp.tile;
    int cY1 = cY0 + vp.tile;
    // 2*cell centre = cX0 + cX1 (integer, no division rounding)
    long long ccx2 = (long long)cX0 + cX1;
    long long ccy2 = (long long)cY0 + cY1;
    // frame rect drawn size
    int dw = (L.info.w * num + den / 2) / den;
    int dh = (L.info.h * num + den / 2) / den;
    // desired eff centre offset inside the drawn frame rect
    // eff centre in source px * scale = (eb.centreX2 * num / den) / 2
    // dstX2 (2*top-left of drawn frame rect) = ccx2 - (2*effCx*num/den)
    long long effCxNum = eb.centreX2() * (long long)num;  // 2*centre*num (per den)
    long long effCyNum = eb.centreY2() * (long long)num;
    long long dstX = (ccx2 * den - effCxNum) / (2 * den);
    long long dstY = (ccy2 * den - effCyNum) / (2 * den);
    (void)dw;
    (void)dh;
    BlitResult br = blitScaled(f.img, L, int(dstX), int(dstY), num, den);
    Placement p;
    p.name = "hero";
    p.hero = true;
    p.cellX0 = cX0;
    p.cellY0 = cY0;
    p.cellX1 = cX1;
    p.cellY1 = cY1;
    p.effX0 = br.x0;
    p.effY0 = br.y0;
    p.effX1 = br.x1;
    p.effY1 = br.y1;
    p.opaque = br.opaque;
    p.srcEffW = eb.w();
    p.srcEffH = eb.h();
    p.scaleNum = num;
    p.scaleDen = den;
    p.centreX2 = (long long)br.x0 + br.x1;
    p.centreY2 = (long long)br.y0 + br.y1;
    p.centreIn = br.any && p.centreX2 >= 2LL * cX0 && p.centreX2 <= 2LL * (cX1 - 1) &&
                 p.centreY2 >= 2LL * cY0 && p.centreY2 <= 2LL * (cY1 - 1);
    f.placements.push_back(p);
    return true;
  };
  if (!drawHero()) return false;

  // --- stacks, back-to-front by y (stable)
  std::vector<int> order(sc.stacks.size());
  for (size_t i = 0; i < order.size(); i++) order[i] = int(i);
  for (size_t i = 1; i < order.size(); i++) {
    for (size_t j = i; j > 0 && sc.stacks[size_t(order[j])].y < sc.stacks[size_t(order[j - 1])].y; j--) {
      std::swap(order[j], order[j - 1]);
    }
  }
  for (int idx : order) {
    const VpStack& st = sc.stacks[size_t(idx)];
    std::string e;
    const DefFile* dp = assets.readDef(st.def, &e);
    if (!dp) {
      if (err) *err = "render: stack " + st.name + ": " + e;
      return false;
    }
    const DefFile& d = *dp;
    std::string kind = "standing";
    if (idx == opt.actor && !opt.activeKind.empty()) kind = opt.activeKind;
    int gid = groupForRole(d, st, kind);
    int n = d.groupFrames(gid);
    if (n == 0) continue;
    int fi = 0;
    if (idx == opt.actor) fi = opt.animFrame % n;
    Layer L;
    L.def = d;
    if (!d.decodeFrame(gid, fi, L.px, L.info, &e)) {
      if (err) *err = "render: stack " + st.name + " frame: " + e;
      return false;
    }
    Box eb = effBBox(L.px, L.info.w, L.info.h);
    if (!eb.any()) continue;
    // uniform scale so the effective pixel height fits the footprint (one
    // cell small / 1.5 cells big): the frame-rect effective-pixel centre is
    // anchored on the centre of the cell (small) or the two-cell footprint
    // (big). No full-canvas bottom-centre anchor is ever used.
    int num = 1, den = 1;
    vpUnitScale(vp.tile, st.big, eb.w(), eb.h(), &num, &den);
    int cX0, cY0, cX1, cY1;
    if (st.big) {
      cX0 = st.x * vp.tile - vx;
      cY0 = st.y * vp.tile - vy;
      cX1 = (st.x + 2) * vp.tile - vx;
      cY1 = (st.y + 1) * vp.tile - vy;
    } else {
      cX0 = st.x * vp.tile - vx;
      cY0 = st.y * vp.tile - vy;
      cX1 = cX0 + vp.tile;
      cY1 = cY0 + vp.tile;
    }
    long long ccx2 = (long long)cX0 + cX1;
    long long ccy2 = (long long)cY0 + cY1;
    long long effCxNum = eb.centreX2() * (long long)num;
    long long effCyNum = eb.centreY2() * (long long)num;
    long long dstX = (ccx2 * den - effCxNum) / (2 * den);
    long long dstY = (ccy2 * den - effCyNum) / (2 * den);
    BlitResult br = blitScaled(f.img, L, int(dstX), int(dstY), num, den);
    Placement p;
    p.name = st.name;
    p.hero = false;
    p.big = st.big;
    p.cellX0 = cX0;
    p.cellY0 = cY0;
    p.cellX1 = cX1;
    p.cellY1 = cY1;
    p.effX0 = br.x0;
    p.effY0 = br.y0;
    p.effX1 = br.x1;
    p.effY1 = br.y1;
    p.opaque = br.opaque;
    p.srcEffW = eb.w();
    p.srcEffH = eb.h();
    p.scaleNum = num;
    p.scaleDen = den;
    p.centreX2 = (long long)br.x0 + br.x1;
    p.centreY2 = (long long)br.y0 + br.y1;
    p.centreIn = br.any && p.centreX2 >= 2LL * cX0 && p.centreX2 <= 2LL * (cX1 - 1) &&
                 p.centreY2 >= 2LL * cY0 && p.centreY2 <= 2LL * (cY1 - 1);
    f.placements.push_back(p);
  }

  out = f;
  return true;
}

bool vpCheckPlacements(const VpFrame& f, int cellPx, std::string* why) {
  for (const auto& p : f.placements) {
    if (!p.centreIn) {
      if (why) {
        char buf[256];
        std::snprintf(buf, sizeof buf, "%s: effective centre (%lld,%lld)/2 outside cell [%d,%d..%d,%d]", p.name.c_str(),
                      p.centreX2, p.centreY2, p.cellX0, p.cellY0, p.cellX1 - 1, p.cellY1 - 1);
        *why = buf;
      }
      return false;
    }
    if (p.hero) {
      int ebH = p.effY1 - p.effY0;
      int minH = (cellPx * 4 + 4) / 5;
      if (cellPx <= 32 && minH < 26) minH = 26;
      if (ebH < minH) {
        if (why) {
          char buf[256];
          std::snprintf(buf, sizeof buf, "hero effective height %d < %d (cell %d px)", ebH, minH, cellPx);
          *why = buf;
        }
        return false;
      }
    }
  }
  return true;
}

// ------------------------------------------------------------------ output

namespace {

uint32_t crc32(const uint8_t* d, size_t n) {
  static uint32_t table[256];
  static bool init = false;
  if (!init) {
    for (uint32_t i = 0; i < 256; i++) {
      uint32_t c = i;
      for (int k = 0; k < 8; k++) c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
      table[i] = c;
    }
    init = true;
  }
  uint32_t c = 0xFFFFFFFFu;
  for (size_t i = 0; i < n; i++) c = table[(c ^ d[i]) & 0xFFu] ^ (c >> 8);
  return c ^ 0xFFFFFFFFu;
}

uint32_t adler32(const uint8_t* d, size_t n) {
  uint32_t a = 1, b = 0;
  for (size_t i = 0; i < n; i++) {
    a = (a + d[i]) % 65521u;
    b = (b + a) % 65521u;
  }
  return (b << 16) | a;
}

struct BitWriter {
  std::vector<uint8_t> out;
  uint32_t bitBuf = 0;
  int bitCnt = 0;
  void putLSB(uint32_t v, int n) {
    bitBuf |= (v << bitCnt);
    bitCnt += n;
    while (bitCnt >= 8) {
      out.push_back(uint8_t(bitBuf & 0xFF));
      bitBuf >>= 8;
      bitCnt -= 8;
    }
  }
  // putMSB writes the n-bit Huffman code MSB-first into the LSB-first bit
  // stream (DEFLATE packs Huffman codes most-significant-bit first).
  void putMSB(uint32_t code, int n) {
    uint32_t r = 0;
    for (int i = 0; i < n; i++) {
      r = (r << 1) | ((code >> i) & 1u);
    }
    putLSB(r, n);
  }
  void flush() {
    if (bitCnt > 0) out.push_back(uint8_t(bitBuf & 0xFF));
    bitBuf = 0;
    bitCnt = 0;
  }
};

// deflate fixed-Huffman literal encoding of a byte stream (block type 1),
// RFC 1951 §3.2.6: literal 0..143 = 8-bit codes 0x30+sym, 144..255 = 9-bit
// codes 0x190+(sym-144), end-of-block 256 = 7-bit code 0.
void deflateFixed(const std::vector<uint8_t>& in, std::vector<uint8_t>& out) {
  BitWriter bw;
  bw.putLSB(1, 1);  // BFINAL=1
  bw.putLSB(1, 2);  // BTYPE=01 fixed Huffman
  for (uint8_t b : in) {
    if (b <= 143) {
      bw.putMSB(0x30u + uint32_t(b), 8);
    } else {
      bw.putMSB(0x190u + uint32_t(b - 144), 9);
    }
  }
  bw.putMSB(0, 7);  // end-of-block symbol 256
  bw.flush();
  out.insert(out.end(), bw.out.begin(), bw.out.end());
}

void pushBE32(std::vector<uint8_t>& v, uint32_t x) {
  v.push_back(uint8_t(x >> 24));
  v.push_back(uint8_t(x >> 16));
  v.push_back(uint8_t(x >> 8));
  v.push_back(uint8_t(x));
}

void pushChunk(std::vector<uint8_t>& out, const char* type, const std::vector<uint8_t>& data) {
  pushBE32(out, uint32_t(data.size()));
  size_t start = out.size();
  out.insert(out.end(), type, type + 4);
  out.insert(out.end(), data.begin(), data.end());
  uint32_t c = crc32(out.data() + start, out.size() - start);
  pushBE32(out, c);
}

}  // namespace

bool vpWritePNG(const std::string& path, const RgbImage& img, std::string* shaOut, std::string* err) {
  std::vector<uint8_t> out;
  const uint8_t sig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
  out.insert(out.end(), sig, sig + 8);
  // IHDR
  std::vector<uint8_t> ihdr;
  pushBE32(ihdr, uint32_t(img.w));
  pushBE32(ihdr, uint32_t(img.h));
  ihdr.push_back(8);  // bit depth
  ihdr.push_back(2);  // colour type RGB
  ihdr.push_back(0);
  ihdr.push_back(0);
  ihdr.push_back(0);
  pushChunk(out, "IHDR", ihdr);
  // raw scanlines with filter byte 0
  std::vector<uint8_t> raw;
  raw.reserve(size_t(img.h) * (1 + size_t(img.w) * 3));
  for (int y = 0; y < img.h; y++) {
    raw.push_back(0);
    const uint8_t* row = &img.pix[size_t(y) * size_t(img.w) * 3];
    raw.insert(raw.end(), row, row + size_t(img.w) * 3);
  }
  std::vector<uint8_t> z;
  z.push_back(0x78);
  z.push_back(0x01);
  deflateFixed(raw, z);
  uint32_t ad = adler32(raw.data(), raw.size());
  z.push_back(uint8_t(ad >> 24));
  z.push_back(uint8_t(ad >> 16));
  z.push_back(uint8_t(ad >> 8));
  z.push_back(uint8_t(ad));
  pushChunk(out, "IDAT", z);
  pushChunk(out, "IEND", std::vector<uint8_t>());
  if (!writeFileBytes(path, out)) {
    if (err) *err = "png: cannot write " + path;
    return false;
  }
  if (shaOut) *shaOut = sha256Hex(out.data(), out.size());
  return true;
}

namespace {

// quantize: 6x6x6 colour cube (216) + 40 greys = 256 entries.
struct Palette6 {
  uint8_t rgb[256][3];
  Palette6() {
    int i = 0;
    for (int r = 0; r < 6; r++)
      for (int g = 0; g < 6; g++)
        for (int b = 0; b < 6; b++) {
          rgb[i][0] = uint8_t(r * 51);
          rgb[i][1] = uint8_t(g * 51);
          rgb[i][2] = uint8_t(b * 51);
          i++;
        }
    for (int k = 0; k < 40; k++) {
      uint8_t v = uint8_t(k * 255 / 39);
      rgb[i][0] = v;
      rgb[i][1] = v;
      rgb[i][2] = v;
      i++;
    }
  }
  int nearest(uint8_t r, uint8_t g, uint8_t b) const {
    int best = 0;
    int bestD = 1 << 30;
    for (int i = 0; i < 256; i++) {
      int dr = int(rgb[i][0]) - int(r);
      int dg = int(rgb[i][1]) - int(g);
      int db = int(rgb[i][2]) - int(b);
      int d = dr * dr + dg * dg + db * db;
      if (d < bestD) {
        bestD = d;
        best = i;
      }
    }
    return best;
  }
};

void lzwEncode(const std::vector<uint8_t>& idx, int minCode, std::vector<uint8_t>& out) {
  // GIF LZW (variable-width codes 1<<minCode .. 12 bits, clear code on table
  // full). Standard LZW dictionary keyed by (prefix code, next symbol byte).
  int clearCode = 1 << minCode;
  int endCode = clearCode + 1;
  int nextCode = clearCode + 2;
  int codeSize = minCode + 1;
  BitWriter bw;
  auto emit = [&](int code) { bw.putLSB(uint32_t(code), codeSize); };
  emit(clearCode);
  std::vector<int> dict(size_t(1) << 20, -1);  // key = (prefix<<8)|c, -1 = absent
  std::vector<int> touched;
  int prefix = -1;
  for (size_t i = 0; i < idx.size(); i++) {
    int c = idx[i];
    if (prefix < 0) {
      prefix = c;
      continue;
    }
    int key = (prefix << 8) | c;
    if (dict[size_t(key)] >= 0) {
      prefix = dict[size_t(key)];
      continue;
    }
    emit(prefix);
    if (nextCode < 4096) {
      dict[size_t(key)] = nextCode++;
      touched.push_back(key);
      if (nextCode > (1 << codeSize) && codeSize < 12) codeSize++;
    } else {
      emit(clearCode);
      for (int k : touched) dict[size_t(k)] = -1;
      touched.clear();
      nextCode = clearCode + 2;
      codeSize = minCode + 1;
    }
    prefix = c;
  }
  if (prefix >= 0) emit(prefix);
  emit(endCode);
  bw.flush();
  // GIF sub-blocks
  size_t pos = 0;
  while (pos < bw.out.size()) {
    size_t n = bw.out.size() - pos;
    if (n > 255) n = 255;
    out.push_back(uint8_t(n));
    out.insert(out.end(), bw.out.begin() + long(pos), bw.out.begin() + long(pos + n));
    pos += n;
  }
  out.push_back(0);  // block terminator
}

void pushLE16(std::vector<uint8_t>& v, uint16_t x) {
  v.push_back(uint8_t(x & 0xFF));
  v.push_back(uint8_t(x >> 8));
}

}  // namespace

bool vpWriteGIF(const std::string& path, const std::vector<GifFrame>& frames, std::string* shaOut,
                std::string* err) {
  if (frames.empty()) {
    if (err) *err = "gif: no frames";
    return false;
  }
  static const Palette6 pal;
  int w = frames[0].img.w, h = frames[0].img.h;
  std::vector<uint8_t> out;
  out.insert(out.end(), {'G', 'I', 'F', '8', '9', 'a'});
  pushLE16(out, uint16_t(w));
  pushLE16(out, uint16_t(h));
  out.push_back(0xF7);  // global palette, 256 colours, 8 bits per primary
  out.push_back(0);     // background colour index
  out.push_back(0);     // aspect ratio
  for (int i = 0; i < 256; i++) {
    out.push_back(pal.rgb[i][0]);
    out.push_back(pal.rgb[i][1]);
    out.push_back(pal.rgb[i][2]);
  }
  // NETSCAPE2.0 loop forever
  out.push_back(0x21);
  out.push_back(0xFF);
  out.push_back(11);
  const char* ns = "NETSCAPE2.0";
  out.insert(out.end(), ns, ns + 11);
  out.push_back(3);
  out.push_back(1);
  pushLE16(out, 0);
  out.push_back(0);
  for (const auto& fr : frames) {
    if (fr.img.w != w || fr.img.h != h) continue;
    // graphic control extension
    out.push_back(0x21);
    out.push_back(0xF9);
    out.push_back(4);
    out.push_back(0);  // disposal 0, no transparency
    pushLE16(out, uint16_t(fr.delayCs > 0 ? fr.delayCs : 8));
    out.push_back(0);
    out.push_back(0);
    // image descriptor
    out.push_back(0x2C);
    pushLE16(out, 0);
    pushLE16(out, 0);
    pushLE16(out, uint16_t(w));
    pushLE16(out, uint16_t(h));
    out.push_back(0);
    std::vector<uint8_t> idx(size_t(w) * size_t(h));
    for (size_t i = 0; i < idx.size(); i++) {
      idx[i] = uint8_t(pal.nearest(fr.img.pix[i * 3], fr.img.pix[i * 3 + 1], fr.img.pix[i * 3 + 2]));
    }
    out.push_back(8);  // LZW minimum code size
    lzwEncode(idx, 8, out);
  }
  out.push_back(0x3B);
  if (!writeFileBytes(path, out)) {
    if (err) *err = "gif: cannot write " + path;
    return false;
  }
  if (shaOut) *shaOut = sha256Hex(out.data(), out.size());
  return true;
}

// ------------------------------------------------------------- default beats

std::vector<VpEvent> vpDefaultEvents(int n, int seed) {
  std::vector<VpEvent> ev;
  if (n <= 0) return ev;
  int rot = seed % n;
  if (rot < 0) rot = -rot;
  for (int i = 0; i < n; i++) {
    int a = (i + rot) % n;
    int t = (a + 1) % n;
    ev.push_back(VpEvent{"attack", a, t, 6});
    ev.push_back(VpEvent{"hit", t, t, 4});
  }
  for (int i = 0; i < n; i++) ev.push_back(VpEvent{"move", i, (i + 1) % n, 6});
  ev.push_back(VpEvent{"death", n - 1, n - 1, 6});
  return ev;
}

}  // namespace vcres
