// dual driver for vcres_h3res.cpp: builds a tiny LOD (stored + zlib entry),
// a RIFF PAL, an 8bpp + 24bpp PCX and a 4-format DEF in memory and prints
// their decoded hashes so g++ and ftlc can be compared.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "vcres/h3res.hpp"
#include "vcres/sha256.hpp"

using namespace vcres;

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

int main() {
  // --- PCX 8bpp 2x2 + palette
  std::vector<uint8_t> d(12 + 4 + 256 * 3, 0);
  put32(d, 0, 4);
  put32(d, 4, 2);
  put32(d, 8, 2);
  d[12] = 0;
  d[13] = 1;
  d[14] = 2;
  d[15] = 1;
  size_t it = 16;
  for (int i = 0; i < 256; i++) {
    d[it + i * 3] = uint8_t(i);
    d[it + i * 3 + 1] = uint8_t(255 - i);
    d[it + i * 3 + 2] = uint8_t((i * 7) & 255);
  }
  PcxImage im;
  std::string err;
  bool pcxOk = pcxParse(d.data(), d.size(), im, &err);
  std::string pcxHash = sha256Hex(pcxRGBA(im, true)).substr(0, 16);
  bool isPcx = pcxIsPCX(d.data(), d.size());

  // --- RIFF PAL
  std::vector<uint8_t> pal(12 + 8 + 4 + 256 * 4, 0);
  std::memcpy(pal.data(), "RIFF", 4);
  put32(pal, 4, uint32_t(pal.size() - 8));
  std::memcpy(pal.data() + 8, "PAL ", 4);
  std::memcpy(pal.data() + 12, "data", 4);
  put32(pal, 16, uint32_t(4 + 256 * 4));
  put16(pal, 20, 0x0300);
  put16(pal, 22, 256);
  for (int i = 0; i < 256; i++) {
    pal[24 + i * 4] = uint8_t(i);
    pal[24 + i * 4 + 1] = uint8_t(255 - i);
    pal[24 + i * 4 + 2] = 7;
  }
  Palette p;
  bool palOk = palParseRIFF(pal.data(), pal.size(), p, &err);

  // --- LOD with 1 stored entry
  std::vector<uint8_t> lod(0x5c + 32, 0);
  std::memcpy(lod.data(), "LOD", 3);
  put32(lod, 8, 1);
  std::memcpy(lod.data() + 0x5c, "X.DEF", 5);
  put32(lod, 0x5c + 16, uint32_t(lod.size()));
  put32(lod, 0x5c + 20, 5);
  put32(lod, 0x5c + 28, 0);
  lod.insert(lod.end(), {'h', 'e', 'l', 'l', 'o'});
  std::vector<LodEntry> es;
  bool lodOk = lodParse(lod.data(), lod.size(), es, &err);
  LodEntry e;
  bool findOk = lodFind(es, "x.def", &e);
  std::vector<uint8_t> payload;
  bool readOk = findOk && lodReadEntry(lod, e, payload, &err);
  std::string payloadHash = sha256Hex(payload).substr(0, 16);

  // --- DEF 4x2 fmt 0/1/2/3 (one group, 4 frames)
  std::vector<uint8_t> df(16 + 256 * 3, 0);
  put32(df, 0, 0x42);
  put32(df, 4, 4);
  put32(df, 8, 2);
  put32(df, 12, 1);
  for (int i = 0; i < 256; i++) {
    df[16 + i * 3] = uint8_t(i);
    df[16 + i * 3 + 1] = uint8_t(255 - i);
    df[16 + i * 3 + 2] = 9;
  }
  size_t g = df.size();
  df.resize(g + 16, 0);
  put32(df, g, 2);
  put32(df, g + 4, 4);
  g += 16;
  const char* names[4] = {"f0", "f1", "f2", "f3"};
  for (int i = 0; i < 4; i++) {
    size_t o = df.size();
    df.resize(o + 13, 0);
    std::memcpy(df.data() + o, names[i], std::strlen(names[i]));
  }
  size_t offPos = df.size();
  df.resize(offPos + 16, 0);
  auto hdr = [&](uint32_t fmt) -> size_t {
    size_t o = df.size();
    df.resize(o + 32, 0);
    put32(df, o, 0);
    put32(df, o + 4, fmt);
    put32(df, o + 8, 4);
    put32(df, o + 12, 2);
    put32(df, o + 16, 4);
    put32(df, o + 20, 2);
    return o;
  };
  uint32_t offs[4];
  offs[0] = uint32_t(hdr(0));
  for (int i = 0; i < 8; i++) df.push_back(uint8_t(i + 1));
  {
    offs[1] = uint32_t(hdr(1));
    size_t pb = df.size();
    df.resize(pb + 8, 0);
    size_t body = df.size();
    put32(df, pb, 8);
    put32(df, pb + 4, uint32_t(body - pb + 6));
    df.push_back(0xFF);
    df.push_back(3);
    df.push_back(7);
    df.push_back(8);
    df.push_back(9);
    df.push_back(10);
    df.push_back(5);
    df.push_back(3);
  }
  {
    offs[2] = uint32_t(hdr(2));
    size_t pb = df.size();
    df.resize(pb + 2, 0);
    put16(df, pb, 2);
    df.push_back(0xE3);
    df.push_back(11);
    df.push_back(12);
    df.push_back(13);
    df.push_back(14);
    df.push_back(0x63);
  }
  {
    offs[3] = uint32_t(hdr(3));
    size_t pb = df.size();
    df.resize(pb + 4, 0);
    size_t body = df.size();
    put16(df, pb, uint16_t(body - pb));
    df.push_back(0xE3);
    df.push_back(21);
    df.push_back(22);
    df.push_back(23);
    df.push_back(24);
    put16(df, pb + 2, uint16_t(df.size() - pb));
    df.push_back(0x43);
  }
  for (int i = 0; i < 4; i++) put32(df, offPos + size_t(i) * 4, offs[i]);
  DefFile f;
  bool defOk = defParse(df.data(), df.size(), f, &err);
  std::string allFrames;
  DefFrameInfo fi;
  std::vector<uint8_t> px;
  for (int i = 0; i < 4; i++) {
    if (f.decodeFrame(2, i, px, fi, &err)) {
      allFrames += sha256Hex(px).substr(0, 8);
    } else {
      allFrames += "ERR";
    }
  }
  std::printf("pcx=%d/%d/%dx%d/%d:%s pal=%d lod=%d/%d:%s def=%d/%zu/%s\n", pcxOk ? 1 : 0,
              isPcx ? 1 : 0, im.w, im.h, im.bpp, pcxHash.c_str(), palOk ? 1 : 0, lodOk ? 1 : 0,
              readOk ? 1 : 0, payloadHash.c_str(), defOk ? 1 : 0, f.groups.size(), allFrames.c_str());
  return 0;
}
