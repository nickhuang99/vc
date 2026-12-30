// vcres/h3res.hpp — clean-room C++ port of the VC Go internal/h3res decoders
// (LOD/PAC directory + zlib inflate, RIFF PAL palette, DEF animation frames
// format 0/1/2/3, H3 PCX 8bpp/24bpp + transparency convention).
//
// Written from the format notes in devdoc/T4-decoders.md (measured facts, no
// third-party code). Only the C++ standard library is used.
#ifndef VCRES_H3RES_HPP
#define VCRES_H3RES_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace vcres {

using Palette = std::array<std::array<uint8_t, 3>, 256>;

// ---------------------------------------------------------------- LOD / PAC

struct LodEntry {
  std::string name;
  uint32_t offset = 0;
  uint32_t fullSize = 0;
  uint32_t compressedSize = 0;
};

// lodParse parses an in-memory LOD/PAC directory. Retains a copy of the data.
bool lodParse(const uint8_t* data, size_t len, std::vector<LodEntry>& entries, std::string* err);
std::vector<LodEntry> lodParse(const std::vector<uint8_t>& data, std::string* err);

// lodFind is case-insensitive (as the original engine does).
bool lodFind(const std::vector<LodEntry>& entries, const std::string& name, LodEntry* out);

// lodReadEntry returns the decompressed bytes of one directory entry: raw
// when compressedSize == 0, else a zlib stream (RFC 1950) with a bare-deflate
// fallback, matching Go internal/h3res/lod.ReadEntry.
bool lodReadEntry(const std::vector<uint8_t>& data, const LodEntry& e, std::vector<uint8_t>& out,
                  std::string* err);

// --------------------------------------------------------------------- PAL

// palParseRIFF parses a Microsoft RIFF "PAL " file (game.pal etc).
bool palParseRIFF(const uint8_t* data, size_t len, Palette& out, std::string* err);

// --------------------------------------------------------------------- DEF

struct DefFrameInfo {
  uint32_t size = 0;
  uint32_t format = 0;
  int fullW = 0;
  int fullH = 0;
  int w = 0;
  int h = 0;
  int left = 0;
  int top = 0;
};

struct DefGroup {
  int id = 0;
  std::vector<std::string> names;
  std::vector<uint32_t> offsets;
};

struct DefFile {
  uint32_t type = 0;
  uint32_t width = 0;
  uint32_t height = 0;
  Palette palette;
  std::vector<DefGroup> groups;
  std::vector<uint8_t> data;

  bool hasGroup(int id, int* indexHint = nullptr) const;
  int groupFrames(int id) const;
  bool frameInfoAt(int id, int idx, DefFrameInfo& out, std::string* err) const;
  bool decodeFrame(int id, int idx, std::vector<uint8_t>& pixels, DefFrameInfo& info,
                   std::string* err) const;
};

bool defParse(const uint8_t* data, size_t len, DefFile& out, std::string* err);

// --------------------------------------------------------------------- PCX

struct PcxImage {
  int w = 0;
  int h = 0;
  int bpp = 0;
  std::vector<uint8_t> pix;
  Palette palette;  // 8bpp only
};

bool pcxIsPCX(const uint8_t* data, size_t len);
bool pcxParse(const uint8_t* data, size_t len, PcxImage& out, std::string* err);

// Transparency convention (measured in devdoc/T4-decoders.md):
//   DEF: palette index 0 = transparent; index 1 = 75% shadow (alpha 64),
//        index 4 = 50% shadow (alpha 128), everything else opaque.
//   PCX 8bpp: palette index 0 (usually magenta 255,0,255) = transparent.
//   PCX 24bpp: pure magenta (255,0,255) = transparent key.
constexpr uint8_t kTransparentIndex = 0;
constexpr std::array<uint8_t, 3> kMagenta = {255, 0, 255};

// defAlpha is the DEF transparency rule used by internal/render (defAlpha).
uint8_t defAlpha(uint8_t paletteIndex);

// pcxRGBA converts a PCX to RGBA (4 bytes per pixel, row-major); transparent
// selects index-0 / pure-magenta alpha 0.
std::vector<uint8_t> pcxRGBA(const PcxImage& im, bool transparent);

// defRGBA blits a decoded DEF frame into an RGBA canvas of fullW x fullH placed
// at (left, top), applying defAlpha on palette indices. Pixels outside the
// frame keep alpha 0; pixels inside with alpha > 0 are written with the
// palette colour.
std::vector<uint8_t> defFrameRGBA(const DefFile& f, const DefFrameInfo& info,
                                  const std::vector<uint8_t>& pixels);

}  // namespace vcres

#endif  // VCRES_H3RES_HPP
