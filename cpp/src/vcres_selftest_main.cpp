// vcres_selftest_main.cpp — deterministic self-test for the clean-room C++
// h3res decoders + makeBFS pathfinding (no external data files).
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "vcres/h3res.hpp"
#include "vcres/inflate.hpp"
#include "vcres/makebfs.hpp"
#include "vcres/sha256.hpp"

using namespace vcres;

static int g_fails = 0;
static int g_checks = 0;

static void check(bool cond, const std::string& name) {
  g_checks++;
  if (!cond) {
    g_fails++;
    std::printf("FAIL %s\n", name.c_str());
  }
}

static void put32(std::vector<uint8_t>& v, size_t at, uint32_t x) {
  v[at] = uint8_t(x);
  v[at + 1] = uint8_t(x >> 8);
  v[at + 2] = uint8_t(x >> 16);
  v[at + 3] = uint8_t(x >> 24);
}
static void put16(std::vector<uint8_t>& v, size_t at, uint16_t x) {
  v[at] = uint8_t(x);
  v[at + 1] = uint8_t(x >> 8);
}

// Encode a zlib stream with a single stored (uncompressed) deflate block.
static std::vector<uint8_t> zlibStored(const std::string& payload) {
  std::vector<uint8_t> out;
  out.push_back(0x78);
  out.push_back(0x9c);
  out.push_back(0x01);  // BFINAL=1, BTYPE=00
  uint16_t len = uint16_t(payload.size());
  out.push_back(uint8_t(len));
  out.push_back(uint8_t(len >> 8));
  out.push_back(uint8_t(~len));
  out.push_back(uint8_t((~len) >> 8));
  for (char c : payload) out.push_back(uint8_t(c));
  uint32_t a = 1, b = 0;
  for (char c : payload) {
    a = (a + uint8_t(c)) % 65521;
    b = (b + a) % 65521;
  }
  uint32_t ad = (b << 16) | a;
  out.push_back(uint8_t(ad >> 24));
  out.push_back(uint8_t(ad >> 16));
  out.push_back(uint8_t(ad >> 8));
  out.push_back(uint8_t(ad));
  return out;
}

static void testShaAndInflate() {
  check(sha256Hex("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
        "sha256 abc");
  check(sha256Hex("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
        "sha256 empty");
  std::string payload = "hello hello hello hello hello hello hello";
  auto z = zlibStored(payload);
  std::vector<uint8_t> out;
  std::string err;
  check(inflateZlib(z.data(), z.size(), out, &err), "inflate zlib stored block ok");
  check(std::string(out.begin(), out.end()) == payload, "inflate zlib stored block payload");
  // bare deflate fallback (skip the 2-byte zlib header and 4-byte trailer)
  std::vector<uint8_t> raw;
  check(inflateRaw(z.data() + 2, z.size() - 6, raw, &err), "inflate raw deflate ok");
  check(std::string(raw.begin(), raw.end()) == payload, "inflate raw payload");
  // corrupt stream must fail loudly
  std::vector<uint8_t> bad = z;
  bad[10] ^= 0xFF;
  check(!inflateZlib(bad.data(), bad.size(), out, &err), "inflate rejects corrupt zlib");
}

static std::vector<uint8_t> buildLod(const std::vector<std::string>& names,
                                     const std::vector<std::string>& payloads,
                                     const std::vector<bool>& compress) {
  size_t hdr = 0x5c + 32 * names.size();
  std::vector<uint8_t> out(hdr, 0);
  out[0] = 'L';
  out[1] = 'O';
  out[2] = 'D';
  put32(out, 8, uint32_t(names.size()));
  uint32_t off = uint32_t(hdr);
  for (size_t i = 0; i < names.size(); i++) {
    size_t o = 0x5c + 32 * i;
    std::memcpy(out.data() + o, names[i].data(), std::min<size_t>(16, names[i].size()));
    std::vector<uint8_t> blob(payloads[i].begin(), payloads[i].end());
    uint32_t comp = 0;
    if (compress[i]) {
      blob = zlibStored(payloads[i]);
      comp = uint32_t(blob.size());
    }
    put32(out, o + 16, off);
    put32(out, o + 20, uint32_t(payloads[i].size()));
    put32(out, o + 28, comp);
    out.insert(out.end(), blob.begin(), blob.end());
    off += uint32_t(blob.size());
  }
  return out;
}

static std::vector<uint8_t> buildRiffPal() {
  std::vector<uint8_t> d(12 + 8 + 4 + 256 * 4, 0);
  std::memcpy(d.data(), "RIFF", 4);
  put32(d, 4, uint32_t(d.size() - 8));
  std::memcpy(d.data() + 8, "PAL ", 4);
  std::memcpy(d.data() + 12, "data", 4);
  put32(d, 16, uint32_t(4 + 256 * 4));
  put16(d, 20, 0x0300);
  put16(d, 22, 256);
  for (int i = 0; i < 256; i++) {
    size_t o = 24 + size_t(i) * 4;
    d[o] = uint8_t(i);
    d[o + 1] = uint8_t(255 - i);
    d[o + 2] = 7;
  }
  return d;
}

static void testLodAndPal() {
  auto raw = buildLod({"A.DEF", "b.txt"}, {"stored-payload", "compressed-payload-payload-payload"},
                      {false, true});
  std::vector<LodEntry> es;
  std::string err;
  check(lodParse(raw.data(), raw.size(), es, &err), "lod parse");
  check(es.size() == 2, "lod entry count");
  LodEntry e;
  check(lodFind(es, "a.def", &e), "lod find case-insensitive");
  std::vector<uint8_t> out;
  check(lodReadEntry(raw, e, out, &err), "lod read stored");
  check(std::string(out.begin(), out.end()) == "stored-payload", "lod stored payload");
  check(lodFind(es, "B.TXT", &e), "lod find uppercase");
  check(lodReadEntry(raw, e, out, &err), "lod read zlib");
  check(std::string(out.begin(), out.end()) == "compressed-payload-payload-payload",
        "lod zlib payload");
  check(!lodFind(es, "missing", &e), "lod missing name");
  std::vector<LodEntry> none;
  check(!lodParse(raw.data(), 4, none, &err), "lod rejects short input");

  auto palRaw = buildRiffPal();
  Palette p;
  check(palParseRIFF(palRaw.data(), palRaw.size(), p, &err), "pal parse riff");
  check(p[0][0] == 0 && p[0][1] == 255 && p[0][2] == 7, "pal entry 0");
  check(p[255][0] == 255 && p[255][1] == 0 && p[255][2] == 7, "pal entry 255");
  check(!palParseRIFF(reinterpret_cast<const uint8_t*>("RIFFxxxxJUNK"), 12, p, &err),
        "pal rejects garbage");
}

static void testPcx() {
  // 8bpp: size=w*h, pixels, 256*3 palette at end.
  std::vector<uint8_t> d(12 + 4 + 256 * 3, 0);
  put32(d, 0, 4);
  put32(d, 4, 2);
  put32(d, 8, 2);
  d[12] = 0;
  d[13] = 1;
  d[14] = 2;
  d[15] = 1;
  size_t it = 16;
  d[it + 0] = 255;
  d[it + 1] = 0;
  d[it + 2] = 255;  // palette[0] magenta
  d[it + 3] = 10;
  d[it + 4] = 20;
  d[it + 5] = 30;  // palette[1]
  d[it + 6] = 40;
  d[it + 7] = 50;
  d[it + 8] = 60;  // palette[2]
  check(pcxIsPCX(d.data(), d.size()), "pcx8 IsPCX");
  PcxImage im;
  std::string err;
  check(pcxParse(d.data(), d.size(), im, &err), "pcx8 parse");
  check(im.bpp == 8 && im.w == 2 && im.h == 2, "pcx8 dims");
  auto rgba = pcxRGBA(im, true);
  check(rgba[3] == 0, "pcx8 transparent index 0");
  check(rgba[4] == 10 && rgba[5] == 20 && rgba[6] == 30 && rgba[7] == 255, "pcx8 pixel 1");
  auto opaque = pcxRGBA(im, false);
  check(opaque[3] == 255 && opaque[0] == 255 && opaque[2] == 255, "pcx8 opaque keeps magenta");

  // 24bpp BGR
  std::vector<uint8_t> d24(12 + 2 * 3, 0);
  put32(d24, 0, 6);
  put32(d24, 4, 2);
  put32(d24, 8, 1);
  d24[12] = 255;
  d24[13] = 0;
  d24[14] = 255;  // BGR magenta
  d24[15] = 1;
  d24[16] = 2;
  d24[17] = 3;  // B,G,R
  PcxImage im24;
  check(pcxParse(d24.data(), d24.size(), im24, &err), "pcx24 parse");
  check(im24.bpp == 24, "pcx24 bpp");
  auto rgba24 = pcxRGBA(im24, true);
  check(rgba24[3] == 0, "pcx24 magenta transparent");
  check(rgba24[4] == 3 && rgba24[5] == 2 && rgba24[6] == 1 && rgba24[7] == 255, "pcx24 BGR->RGB");
  // bad header size is rejected
  std::vector<uint8_t> bad = d24;
  put32(bad, 0, 5);
  check(!pcxParse(bad.data(), bad.size(), im24, &err), "pcx rejects bad size invariant");
  check(!pcxIsPCX(bad.data(), bad.size()), "pcx IsPCX false on bad size");
}

// Builds a tiny DEF: 1 group (id 2) with 4 frames, one per pixel format.
static std::vector<uint8_t> buildDef() {
  // 4x2 pixels each frame; fmt0 raw, fmt1 row runs, fmt2 single offset, fmt3 chunk table.
  std::vector<uint8_t> d(16 + 256 * 3, 0);
  put32(d, 0, 0x42);
  put32(d, 4, 4);
  put32(d, 8, 2);
  put32(d, 12, 1);
  for (int i = 0; i < 256; i++) {
    d[16 + i * 3] = uint8_t(i);
    d[16 + i * 3 + 1] = uint8_t(255 - i);
    d[16 + i * 3 + 2] = 9;
  }
  size_t it = d.size();
  // group header: id=2, cnt=4, 8 unknown
  d.resize(it + 16);
  put32(d, it, 2);
  put32(d, it + 4, 4);
  it += 16;
  // names: 13 bytes each
  const char* names[4] = {"f0", "f1", "f2", "f3"};
  for (int i = 0; i < 4; i++) {
    size_t o = d.size();
    d.resize(o + 13, 0);
    std::memcpy(d.data() + o, names[i], std::strlen(names[i]));
  }
  // offsets placeholder at it2
  size_t offPos = d.size();
  d.resize(offPos + 16, 0);

  auto frameHeader = [&](uint32_t size, uint32_t fmt) -> size_t {
    size_t o = d.size();
    d.resize(o + 32, 0);
    put32(d, o, size);
    put32(d, o + 4, fmt);
    put32(d, o + 8, 4);   // fullW
    put32(d, o + 12, 2);  // fullH
    put32(d, o + 16, 4);  // w
    put32(d, o + 20, 2);  // h
    put32(d, o + 24, 0);
    put32(d, o + 28, 0);
    return o;
  };
  uint32_t offs[4];

  // fmt0: 4x2 raw bytes
  offs[0] = uint32_t(frameHeader(8, 0));
  for (int i = 0; i < 8; i++) d.push_back(uint8_t(i + 1));

  // fmt1: per-row uint32 offsets relative to pixel base; rows are (type,len+1)
  {
    size_t base = d.size() + 32;  // frame header comes first
    offs[1] = uint32_t(frameHeader(0, 1));
    // pixel base = after header = d.size()
    size_t pb = d.size();
    // row table: 2 rows * 4 bytes
    d.resize(pb + 8, 0);
    // body after table
    size_t body = d.size();
    // row 0 at offset 8: seg 0xFF len=4 (raw 4 bytes, 6 bytes total)
    put32(d, pb + 0, 8);
    put32(d, pb + 4, uint32_t(body - pb + 6));  // row 1 offset = row 0 start + 6
    // row 0 : (0xFF, 3) + 4 raw
    d.push_back(0xFF);
    d.push_back(3);
    d.push_back(7);
    d.push_back(8);
    d.push_back(9);
    d.push_back(10);
    // row 1: fill 4 with type 5 → (5, 3)
    d.push_back(5);
    d.push_back(3);
    (void)base;
  }

  // fmt2: u16 offset at pixel base, then (code=seg>>5, len=(seg&31)+1) rows
  {
    offs[2] = uint32_t(frameHeader(0, 2));
    size_t pb = d.size();
    d.resize(pb + 2, 0);  // u16 offset placeholder = 2
    put16(d, pb, 2);
    size_t c = d.size();
    // row 0: raw 4 bytes: seg = (7<<5)|3 = 0xE3, then 4 bytes
    d.push_back(0xE3);
    d.push_back(11);
    d.push_back(12);
    d.push_back(13);
    d.push_back(14);
    // row 1: fill 4 with code 3: seg = (3<<5)|3 = 0x63
    d.push_back(0x63);
    (void)c;
  }

  // fmt3: chunk table h*(w/32 -> min 1) u16 offsets; 1 chunk => 2 rows * 2 bytes
  {
    offs[3] = uint32_t(frameHeader(0, 3));
    size_t pb = d.size();
    d.resize(pb + 4, 0);  // row offset table (2 rows)
    size_t body = d.size();
    put16(d, pb + 0, uint16_t(body - pb));
    // row 0: 4 raw bytes
    d.push_back(0xE3);
    d.push_back(21);
    d.push_back(22);
    d.push_back(23);
    d.push_back(24);
    put16(d, pb + 2, uint16_t(d.size() - pb));
    // row 1: fill 4 with code 2 → seg = (2<<5)|3 = 0x43
    d.push_back(0x43);
  }

  for (int i = 0; i < 4; i++) put32(d, offPos + size_t(i) * 4, offs[i]);
  return d;
}

static void testDef() {
  auto raw = buildDef();
  DefFile f;
  std::string err;
  check(defParse(raw.data(), raw.size(), f, &err), "def parse");
  check(f.type == 0x42 && f.width == 4 && f.height == 2, "def header fields");
  check(f.palette[0][0] == 0 && f.palette[0][1] == 255 && f.palette[0][2] == 9, "def palette[0]");
  check(f.groups.size() == 1 && f.hasGroup(2) && !f.hasGroup(1), "def groups");
  check(f.groupFrames(2) == 4, "def group frame count");
  check(f.groups[0].names[0] == "f0" && f.groups[0].names[3] == "f3", "def frame names");

  std::vector<uint8_t> px;
  DefFrameInfo fi;
  // fmt0
  check(f.decodeFrame(2, 0, px, fi, &err), "def fmt0 decode");
  check(fi.format == 0 && px == std::vector<uint8_t>({1, 2, 3, 4, 5, 6, 7, 8}), "def fmt0 pixels");
  // fmt1
  check(f.decodeFrame(2, 1, px, fi, &err), "def fmt1 decode");
  check(px == std::vector<uint8_t>({7, 8, 9, 10, 5, 5, 5, 5}), "def fmt1 pixels");
  // fmt2
  check(f.decodeFrame(2, 2, px, fi, &err), "def fmt2 decode");
  check(px == std::vector<uint8_t>({11, 12, 13, 14, 3, 3, 3, 3}), "def fmt2 pixels");
  // fmt3
  check(f.decodeFrame(2, 3, px, fi, &err), "def fmt3 decode");
  check(px == std::vector<uint8_t>({21, 22, 23, 24, 2, 2, 2, 2}), "def fmt3 pixels");
  // errors
  check(!f.decodeFrame(9, 0, px, fi, &err), "def missing group error");
  check(!f.frameInfoAt(2, 99, fi, &err), "def missing frame error");

  // transparency rule
  check(defAlpha(0) == 0 && defAlpha(1) == 64 && defAlpha(4) == 128 && defAlpha(9) == 255,
        "defAlpha mapping");
  std::vector<uint8_t> pix = {0, 1, 2, 4};
  DefFrameInfo i2 = fi;
  i2.fullW = 4;
  i2.fullH = 2;
  i2.w = 4;
  i2.h = 1;
  i2.left = 0;
  i2.top = 0;
  auto rgba = defFrameRGBA(f, i2, pix);
  check(rgba.size() == 4 * 2 * 4, "def rgba size");
  check(rgba[3] == 0, "def rgba index 0 transparent");
  check(rgba[4 + 3] == 64, "def rgba index 1 shadow 75%");
  check(rgba[8 + 3] == 255 && rgba[8] == 2, "def rgba index 2 opaque");
  check(rgba[12 + 3] == 128, "def rgba index 4 shadow 50%");
}

static void testMakeBfs() {
  // Neighbour geometry parity: odd-r, cols 1..15 only (VCMI isAvailable).
  check(bfNeighbours(93).size() == 6, "bfs neighbours count interior");
  check(bfNeighbours(0).size() == 2, "bfs neighbours corner side column");
  check(bfDistance(93, 100) == 7, "bfs distance 93->100");
  check(bfOccupiedHex(93, true, 0) == 92 && bfOccupiedHex(93, true, 1) == 94, "bfs occupied hex");

  AccArray acc;
  acc.fill(AccAccessible);
  for (int y = 0; y < kBfHeight; y++) {
    acc[size_t(y * kBfWidth)] = AccSideColumn;
    acc[size_t(kBfWidth - 1 + y * kBfWidth)] = AccSideColumn;
  }
  TurnsArray turns;
  turns.fill(-1);
  MakeBfsParams p;
  p.start = 93;
  p.knownAccessible = {93};
  MakeBfsResult r = makeBFS(acc, turns, p);
  check(r.distances[size_t(93)] == 0, "bfs start distance 0");
  check(r.distances[size_t(110)] == 1, "bfs distance to 110 = 1");
  check(r.distances[size_t(100)] == 7, "bfs distance to 100 = 7");
  check(r.predecessors[size_t(93)] == kInvalidHex, "bfs start has no predecessor");
  check(r.predecessors[size_t(100)] == 99, "bfs predecessor of 100 is 99");
  check(r.distances[size_t(0)] == kInfiniteDist, "bfs side column unreachable");
  check(r.predecessors[size_t(0)] == kInvalidHex, "bfs side column predecessor invalid");

  // Flying: geometric distance, predecessor = start
  MakeBfsParams pf = p;
  pf.flying = true;
  MakeBfsResult rf = makeBFS(acc, turns, pf);
  check(rf.distances[size_t(100)] == 7, "flying distance 93->100");
  check(rf.predecessors[size_t(100)] == 93, "flying predecessor = start");
  check(rf.distances[size_t(0)] == kInfiniteDist, "flying side column unreachable");

  // inaccessible tile never reached; walkers go around it
  AccArray acc2 = acc;
  acc2[size_t(100)] = AccObstacle;
  MakeBfsResult r2 = makeBFS(acc2, turns, p);
  check(r2.distances[size_t(100)] == kInfiniteDist, "obstacle unreachable");
  check(r2.distances[size_t(116)] < kInfiniteDist, "detour around obstacle");

  // Stopper: expansion stops from a stopper hex unless it is in knownAccessible
  MakeBfsParams ps = p;
  ps.stoppers = {94};
  MakeBfsResult rs = makeBFS(acc, turns, ps);
  check(rs.distances[size_t(94)] == 1, "stopper hex itself reachable");
  // 78 is reachable from 76/77 which are expanded before 94: a stopper only
  // blocks EXPANSION from that hex, and 94's other neighbours have alternatives.
  check(rs.predecessors[size_t(78)] != 94, "stopper hex is not a predecessor");
  MakeBfsParams ps4 = p;
  // close all accessible exits of 110 except 94 (93/111/128/127/109 blocked)
  AccArray acc6 = acc;
  acc6[size_t(93)] = AccObstacle;
  acc6[size_t(111)] = AccObstacle;
  acc6[size_t(128)] = AccObstacle;
  acc6[size_t(127)] = AccObstacle;
  acc6[size_t(109)] = AccObstacle;
  ps4.start = 110;
  ps4.knownAccessible = {110};
  ps4.stoppers = {94};
  MakeBfsResult rs4 = makeBFS(acc6, turns, ps4);
  check(rs4.distances[size_t(94)] == 1, "stopper sole exit reached");
  check(rs4.distances[size_t(78)] == kInfiniteDist, "stopper blocks expansion past it");
  MakeBfsParams ps2 = p;
  ps2.stoppers = {93};
  ps2.knownAccessible = {93};
  MakeBfsResult rs2 = makeBFS(acc, turns, ps2);
  check(rs2.distances[size_t(100)] == 7, "stopper on known hex ignored");

  // bypassEnemyStacks: additional cost from destructibleEnemyTurns
  AccArray acc3 = acc;
  acc3[size_t(94)] = AccAliveStack;
  TurnsArray t3;
  t3.fill(-1);
  t3[size_t(94)] = 2;
  MakeBfsParams pb = p;
  pb.bypassEnemyStacks = true;
  MakeBfsResult rb = makeBFS(acc3, t3, pb);
  check(rb.distances[size_t(94)] == 1 + 2, "bypass cost = 1 + turns");
  check(rb.distances[size_t(78)] < kInfiniteDist, "reachable past destructible stack");
  MakeBfsParams pb0 = p;
  pb0.bypassEnemyStacks = false;
  MakeBfsResult rb0 = makeBFS(acc3, t3, pb0);
  check(rb0.distances[size_t(94)] == 1, "destructible stack passable with turn cost even without bypass");
  TurnsArray t3b;
  t3b.fill(-1);
  AccArray acc3b = acc;
  acc3b[size_t(94)] = AccAliveStack;
  MakeBfsResult rb0b = makeBFS(acc3b, t3b, pb0);
  check(rb0b.distances[size_t(94)] == kInfiniteDist, "plain alive stack closed when bypass off");

  // double-wide access requires both hexes accessible
  AccArray acc4 = acc;
  acc4[size_t(92)] = AccObstacle;  // side A double-wide at 93 needs 92
  check(accAccessible(acc4, turns, true, 93, true, 0, false) == false, "dw tile blocked by other hex");
  check(accAccessible(acc, turns, true, 93, true, 0, false) == true, "dw tile accessible");

  // gate passes only with canUseGate
  AccArray acc5 = acc;
  acc5[size_t(95)] = AccGate;
  acc5[size_t(96)] = AccGate;
  check(accAccessible(acc5, turns, true, 95, false, 0, false) == false, "gate closed without canUseGate");
  check(accAccessible(acc5, turns, true, 95, false, 1, true) == true, "gate passable with canUseGate");
}

int main() {
  testShaAndInflate();
  testLodAndPal();
  testPcx();
  testDef();
  testMakeBfs();
  std::printf("vcres selftest: %d checks, %d failed\n", g_checks, g_fails);
  return g_fails == 0 ? 0 : 1;
}
