// vcres_h3res.cpp — clean-room C++ implementation of the VC h3res decoders
// (Go internal/h3res/lod, pal, def, pcx semantics, line-by-line port of the
// format notes in devdoc/T4-decoders.md). Zero third-party dependencies.
#include "vcres/h3res.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>

#include "vcres/inflate.hpp"

namespace vcres {

namespace {

uint32_t u32le(const uint8_t* p) {
  return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}
uint16_t u16le(const uint8_t* p) { return uint16_t(uint16_t(p[0]) | (uint16_t(p[1]) << 8)); }

std::string lowerAscii(std::string s) {
  for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

}  // namespace

// ---------------------------------------------------------------- LOD / PAC

bool lodParse(const uint8_t* data, size_t len, std::vector<LodEntry>& entries, std::string* err) {
  entries.clear();
  if (len < 0x5c) {
    if (err) *err = "lod: file too short";
    return false;
  }
  uint32_t n = u32le(data + 8);
  if (uint64_t(0x5c) + uint64_t(n) * 32 > uint64_t(len)) {
    if (err) *err = "lod: entry count exceeds file size";
    return false;
  }
  entries.reserve(n);
  for (uint32_t i = 0; i < n; i++) {
    size_t o = 0x5c + size_t(i) * 32;
    const uint8_t* rawName = data + o;
    size_t nl = 0;
    while (nl < 16 && rawName[nl] != 0) nl++;
    LodEntry e;
    e.name.assign(reinterpret_cast<const char*>(rawName), nl);
    e.offset = u32le(data + o + 16);
    e.fullSize = u32le(data + o + 20);
    e.compressedSize = u32le(data + o + 28);
    entries.push_back(std::move(e));
  }
  return true;
}

std::vector<LodEntry> lodParse(const std::vector<uint8_t>& data, std::string* err) {
  std::vector<LodEntry> out;
  if (!lodParse(data.data(), data.size(), out, err)) out.clear();
  return out;
}

bool lodFind(const std::vector<LodEntry>& entries, const std::string& name, LodEntry* out) {
  std::string want = lowerAscii(name);
  // Go builds a map lower->index; the LAST duplicate wins.
  bool found = false;
  for (const auto& e : entries) {
    if (lowerAscii(e.name) == want) {
      if (out) *out = e;
      found = true;
    }
  }
  return found;
}

bool lodReadEntry(const std::vector<uint8_t>& data, const LodEntry& e, std::vector<uint8_t>& out,
                  std::string* err) {
  out.clear();
  uint64_t end = uint64_t(e.offset) + uint64_t(e.fullSize);
  if (e.compressedSize != 0) end = uint64_t(e.offset) + uint64_t(e.compressedSize);
  if (end > uint64_t(data.size())) {
    if (err) *err = "lod: entry out of range";
    return false;
  }
  const uint8_t* raw = data.data() + e.offset;
  size_t rawLen = size_t(end) - e.offset;
  if (e.compressedSize == 0) {
    out.assign(raw, raw + rawLen);
    return true;
  }
  std::string e1;
  if (inflateZlib(raw, rawLen, out, &e1)) return true;
  std::string e2;
  if (inflateRaw(raw, rawLen, out, &e2)) return true;
  if (err) *err = "lod: inflate failed: " + e1 + " / " + e2;
  return false;
}

// --------------------------------------------------------------------- PAL

bool palParseRIFF(const uint8_t* data, size_t len, Palette& out, std::string* err) {
  out = Palette{};
  if (len < 20 || std::memcmp(data, "RIFF", 4) != 0 || std::memcmp(data + 8, "PAL ", 4) != 0) {
    if (err) *err = "pal: not a RIFF PAL file";
    return false;
  }
  size_t it = 12;
  while (it + 8 <= len) {
    const char* id = reinterpret_cast<const char*>(data + it);
    uint32_t sz = u32le(data + it + 4);
    size_t body = it + 8;
    if (std::memcmp(id, "data", 4) == 0) {
      if (body + 4 > len || body + sz > len) {
        if (err) *err = "pal: truncated data chunk";
        return false;
      }
      int n = int(u16le(data + body + 2));
      if (n > 256) n = 256;
      for (int i = 0; i < n; i++) {
        size_t o = body + 4 + size_t(i) * 4;
        if (o + 3 > len) {
          if (err) *err = "pal: truncated entry";
          return false;
        }
        out[i] = {data[o], data[o + 1], data[o + 2]};
      }
      return true;
    }
    it = body + sz + (sz & 1);
  }
  if (err) *err = "pal: no data chunk";
  return false;
}

// --------------------------------------------------------------------- DEF

bool DefFile::hasGroup(int id, int* indexHint) const {
  // Go byID map: last duplicate wins.
  for (int i = int(groups.size()) - 1; i >= 0; i--) {
    if (groups[size_t(i)].id == id) {
      if (indexHint) *indexHint = i;
      return true;
    }
  }
  return false;
}

int DefFile::groupFrames(int id) const {
  int hint = -1;
  if (!hasGroup(id, &hint)) return 0;
  return int(groups[size_t(hint)].offsets.size());
}

bool DefFile::frameInfoAt(int id, int idx, DefFrameInfo& out, std::string* err) const {
  int gi = -1;
  if (!hasGroup(id, &gi)) {
    if (err) *err = "def: no group";
    return false;
  }
  const DefGroup& g = groups[size_t(gi)];
  if (idx < 0 || idx >= int(g.offsets.size())) {
    if (err) *err = "def: group has no frame";
    return false;
  }
  uint32_t off = g.offsets[size_t(idx)];
  if (size_t(off) + 32 > data.size()) {
    if (err) *err = "def: frame offset out of range";
    return false;
  }
  auto u = [&](int k) { return u32le(data.data() + off + size_t(k) * 4); };
  out.size = u(0);
  out.format = u(1);
  out.fullW = int(u(2));
  out.fullH = int(u(3));
  out.w = int(u(4));
  out.h = int(u(5));
  out.left = int(u(6));
  out.top = int(u(7));
  return true;
}

bool defParse(const uint8_t* data, size_t len, DefFile& out, std::string* err) {
  out = DefFile{};
  if (len < size_t(16 + 256 * 3)) {
    if (err) *err = "def: file too short";
    return false;
  }
  out.type = u32le(data);
  out.width = u32le(data + 4);
  out.height = u32le(data + 8);
  int n = int(u32le(data + 12));
  size_t it = 16;
  for (int i = 0; i < 256; i++) {
    out.palette[size_t(i)] = {data[it], data[it + 1], data[it + 2]};
    it += 3;
  }
  for (int b = 0; b < n; b++) {
    if (it + 16 > len) {
      if (err) *err = "def: truncated group header";
      return false;
    }
    int id = int(u32le(data + it));
    int cnt = int(u32le(data + it + 4));
    it += 16;
    if (cnt < 0 || it + size_t(cnt) * 13 + size_t(cnt) * 4 > len) {
      if (err) *err = "def: truncated group";
      return false;
    }
    DefGroup g;
    g.id = id;
    g.names.resize(size_t(cnt));
    g.offsets.resize(size_t(cnt));
    for (int j = 0; j < cnt; j++) {
      const uint8_t* nm = data + it;
      size_t nl = 0;
      while (nl < 13 && nm[nl] != 0) nl++;
      g.names[size_t(j)].assign(reinterpret_cast<const char*>(nm), nl);
      it += 13;
    }
    for (int j = 0; j < cnt; j++) {
      g.offsets[size_t(j)] = u32le(data + it);
      it += 4;
    }
    out.groups.push_back(std::move(g));
  }
  out.data.assign(data, data + len);
  return true;
}

bool DefFile::decodeFrame(int id, int idx, std::vector<uint8_t>& px, DefFrameInfo& info,
                          std::string* err) const {
  int gi = -1;
  if (!hasGroup(id, &gi)) {
    if (err) *err = "def: no group";
    return false;
  }
  const DefGroup& g = groups[size_t(gi)];
  if (idx < 0 || idx >= int(g.offsets.size())) {
    if (err) *err = "def: group has no frame";
    return false;
  }
  size_t off = g.offsets[size_t(idx)];
  const std::vector<uint8_t>& d = data;
  if (!frameInfoAt(id, idx, info, err)) return false;
  int64_t cur = int64_t(off) + 32;
  if (info.format == 1 && info.w > info.fullW && info.h > info.fullH) {
    info.left = 0;
    info.top = 0;
    info.w = info.fullW;
    info.h = info.fullH;
    cur -= 16;
  }
  if (info.w < 0 || info.h < 0 || info.w > (1 << 16) || info.h > (1 << 16)) {
    if (err) *err = "def: bad frame dimensions";
    return false;
  }
  if (cur < 0 || size_t(cur) > d.size()) {
    if (err) *err = "def: frame pixel base out of range";
    return false;
  }
  size_t base = size_t(cur);
  size_t w = size_t(info.w), h = size_t(info.h);
  px.assign(w * h, 0);
  if (w == 0 || h == 0) return true;
  const size_t L = d.size();
  auto put = [&](size_t at, uint8_t v) { px[at] = v; };
  switch (info.format) {
    case 0: {
      if (base + w * h > L) {
        if (err) *err = "def: raw data truncated";
        return false;
      }
      std::memcpy(px.data(), d.data() + base, w * h);
      return true;
    }
    case 1: {
      if (base + h * 4 > L) {
        if (err) *err = "def: row table truncated";
        return false;
      }
      for (size_t y = 0; y < h; y++) {
        uint32_t rowOff = u32le(d.data() + base + y * 4);
        size_t c = base + size_t(rowOff);
        size_t x = 0;
        while (x < w) {
          if (c + 2 > L) {
            if (err) *err = "def: fmt1 row truncated";
            return false;
          }
          int segType = int(d[c]);
          size_t length = size_t(int(d[c + 1])) + 1;
          c += 2;
          size_t n = length;
          if (x + n > w) n = w - x;
          if (segType == 0xFF) {
            if (c + n > L) {
              if (err) *err = "def: fmt1 raw run truncated";
              return false;
            }
            std::memcpy(px.data() + y * w + x, d.data() + c, n);
            c += length;
          } else {
            for (size_t k = 0; k < n; k++) put(y * w + x + k, uint8_t(segType));
          }
          x += length;
        }
      }
      return true;
    }
    case 2:
    case 3: {
      size_t c = 0;
      size_t chunks = 1;
      if (info.format == 3) {
        chunks = w / 32;
        if (chunks < 1) chunks = 1;
        if (base + h * chunks * 2 > L) {
          if (err) *err = "def: fmt3 offset table truncated";
          return false;
        }
      } else {
        if (base + 2 > L) {
          if (err) *err = "def: fmt2 offset truncated";
          return false;
        }
        c = base + size_t(u16le(d.data() + base));
      }
      for (size_t y = 0; y < h; y++) {
        if (info.format == 3) {
          size_t o = base + y * chunks * 2;
          c = base + size_t(u16le(d.data() + o));
        }
        size_t x = 0;
        while (x < w) {
          if (c >= L) {
            if (err) *err = "def: fmt2/3 row truncated";
            return false;
          }
          int seg = int(d[c]);
          c++;
          int code = seg >> 5;
          size_t length = size_t(seg & 31) + 1;
          size_t n = length;
          if (x + n > w) n = w - x;
          if (code == 7) {
            if (c + n > L) {
              if (err) *err = "def: fmt2/3 raw run truncated";
              return false;
            }
            std::memcpy(px.data() + y * w + x, d.data() + c, n);
            c += length;
          } else {
            for (size_t k = 0; k < n; k++) put(y * w + x + k, uint8_t(code));
          }
          x += length;
        }
      }
      return true;
    }
    default:
      if (err) *err = "def: unsupported pixel format";
      return false;
  }
}

// --------------------------------------------------------------------- PCX

bool pcxIsPCX(const uint8_t* data, size_t len) {
  if (len < 12) return false;
  uint64_t sz = u32le(data);
  uint64_t w = u32le(data + 4);
  uint64_t h = u32le(data + 8);
  return sz == w * h || sz == w * h * 3;
}

bool pcxParse(const uint8_t* data, size_t len, PcxImage& out, std::string* err) {
  out = PcxImage{};
  if (len < 12) {
    if (err) *err = "pcx: file too short";
    return false;
  }
  uint32_t sz = u32le(data);
  int w = int(u32le(data + 4));
  int h = int(u32le(data + 8));
  if (w <= 0 || h <= 0) {
    if (err) *err = "pcx: bad dimensions";
    return false;
  }
  out.w = w;
  out.h = h;
  uint64_t wh = uint64_t(w) * uint64_t(h);
  if (uint64_t(sz) == wh) {
    out.bpp = 8;
    if (uint64_t(12) + wh > len) {
      if (err) *err = "pcx: pixel data truncated";
      return false;
    }
    out.pix.assign(data + 12, data + 12 + wh);
    if (uint64_t(len) < uint64_t(12) + wh + 256 * 3) {
      if (err) *err = "pcx: palette truncated";
      return false;
    }
    size_t it = len - 256 * 3;
    for (int i = 0; i < 256; i++) {
      out.palette[size_t(i)] = {data[it], data[it + 1], data[it + 2]};
      it += 3;
    }
    return true;
  }
  if (uint64_t(sz) == wh * 3) {
    out.bpp = 24;
    if (uint64_t(12) + wh * 3 > len) {
      if (err) *err = "pcx: pixel data truncated";
      return false;
    }
    out.pix.assign(data + 12, data + 12 + wh * 3);
    return true;
  }
  if (err) *err = "pcx: header size does not equal w*h or w*h*3";
  return false;
}

// ------------------------------------------------------- transparency rules

uint8_t defAlpha(uint8_t paletteIndex) {
  switch (paletteIndex) {
    case 0:
      return 0;
    case 1:
      return 64;
    case 4:
      return 128;
  }
  return 255;
}

std::vector<uint8_t> pcxRGBA(const PcxImage& im, bool transparent) {
  size_t n = size_t(im.w) * size_t(im.h);
  std::vector<uint8_t> out(n * 4, 0);
  for (size_t i = 0; i < n; i++) {
    uint8_t r = 0, g = 0, b = 0, a = 255;
    if (im.bpp == 8) {
      uint8_t c = im.pix[i];
      if (transparent && c == kTransparentIndex) a = 0;
      const auto& p = im.palette[c];
      r = p[0];
      g = p[1];
      b = p[2];
    } else {
      uint8_t b0 = im.pix[i * 3], g0 = im.pix[i * 3 + 1], r0 = im.pix[i * 3 + 2];
      if (transparent && r0 == kMagenta[0] && g0 == kMagenta[1] && b0 == kMagenta[2]) a = 0;
      r = r0;
      g = g0;
      b = b0;
    }
    out[i * 4] = r;
    out[i * 4 + 1] = g;
    out[i * 4 + 2] = b;
    out[i * 4 + 3] = a;
  }
  return out;
}

std::vector<uint8_t> defFrameRGBA(const DefFile& f, const DefFrameInfo& info,
                                  const std::vector<uint8_t>& pixels) {
  int fw = info.fullW > 0 ? info.fullW : info.w;
  int fh = info.fullH > 0 ? info.fullH : info.h;
  if (fw <= 0 || fh <= 0) return {};
  std::vector<uint8_t> out(size_t(fw) * size_t(fh) * 4, 0);
  for (int y = 0; y < info.h; y++) {
    int dy = info.top + y;
    if (dy < 0 || dy >= fh) continue;
    for (int x = 0; x < info.w; x++) {
      int dx = info.left + x;
      if (dx < 0 || dx >= fw) continue;
      uint8_t idx = pixels[size_t(y) * size_t(info.w) + size_t(x)];
      uint8_t a = defAlpha(idx);
      if (a == 0) continue;
      const auto& p = f.palette[idx];
      size_t o = (size_t(dy) * size_t(fw) + size_t(dx)) * 4;
      out[o] = p[0];
      out[o + 1] = p[1];
      out[o + 2] = p[2];
      out[o + 3] = a;
    }
  }
  return out;
}

}  // namespace vcres
