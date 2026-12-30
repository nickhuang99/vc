// vcres_manifest.cpp — C++ side of the per-sample hash manifest: prints one
// hash line per decoded sample of H3sprite.lod / H3bitmap.lod, identical in
// format to `go run ./cmd/vcres-manifest --lod DIR`. cpp/run.sh diffs both.
//
// Usage: vcres_manifest --lod DIR
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include "vcres/h3res.hpp"
#include "vcres/sha256.hpp"

using namespace vcres;

namespace {

std::string g16(const uint8_t* d, size_t n) { return sha256Hex(d, n).substr(0, 32); }
std::string g16(const std::vector<uint8_t>& v) { return g16(v.data(), v.size()); }

std::string lower(std::string s) {
  for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

__attribute__((unused)) bool endsWith(const std::string& s, const char* suf) {
  size_t n = std::strlen(suf);
  return s.size() >= n && s.compare(s.size() - n, n, suf) == 0;
}

std::string palHex(const Palette& p) {
  std::vector<uint8_t> b;
  b.reserve(256 * 3);
  for (int i = 0; i < 256; i++) {
    b.push_back(p[size_t(i)][0]);
    b.push_back(p[size_t(i)][1]);
    b.push_back(p[size_t(i)][2]);
  }
  return g16(b);
}

bool readFile(const std::string& path, std::vector<uint8_t>& out) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  f.seekg(0, std::ios::end);
  std::streamoff n = f.tellg();
  f.seekg(0, std::ios::beg);
  out.resize(size_t(n));
  if (n > 0) f.read(reinterpret_cast<char*>(out.data()), n);
  return bool(f) || f.eof();
}

}  // namespace

int main(int argc, char** argv) {
  std::string lodDir;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    if (a == "--lod" && i + 1 < argc) {
      lodDir = argv[++i];
    } else if (a.rfind("--lod=", 0) == 0) {
      lodDir = a.substr(6);
    }
  }
  if (lodDir.empty()) {
    std::fprintf(stderr, "vcres_manifest: --lod is required\n");
    return 2;
  }
  std::vector<uint8_t> spData, bmData;
  if (!readFile(lodDir + "/H3sprite.lod", spData) || !readFile(lodDir + "/H3bitmap.lod", bmData)) {
    std::fprintf(stderr, "vcres_manifest: cannot read LOD files in %s\n", lodDir.c_str());
    return 1;
  }
  std::vector<LodEntry> sp, bm;
  std::string err;
  if (!lodParse(spData.data(), spData.size(), sp, &err)) {
    std::fprintf(stderr, "vcres_manifest: sprite lod: %s\n", err.c_str());
    return 1;
  }
  if (!lodParse(bmData.data(), bmData.size(), bm, &err)) {
    std::fprintf(stderr, "vcres_manifest: bitmap lod: %s\n", err.c_str());
    return 1;
  }

  std::vector<std::string> lines;
  int defEntries = 0, frameTotal = 0, pcxEntries = 0, palEntries = 0;
  char buf[1024];

  for (const auto& e : sp) {
    std::vector<uint8_t> raw;
    if (!lodReadEntry(spData, e, raw, &err)) {
      lines.push_back("ERR " + e.name + " " + err);
      continue;
    }
    std::string l = lower(e.name);
    if (!endsWith(l, ".def")) {
      std::snprintf(buf, sizeof buf, "LODSP %s %zu %s", l.c_str(), raw.size(), g16(raw).c_str());
      lines.push_back(buf);
      continue;
    }
    DefFile d;
    if (!defParse(raw.data(), raw.size(), d, &err)) {
      lines.push_back("ERR " + e.name + " " + err);
      continue;
    }
    defEntries++;
    std::string nameBuf;
    for (const auto& g : d.groups) {
      for (const auto& nm : g.names) {
        nameBuf += nm;
        nameBuf.push_back('\0');
      }
    }
    std::snprintf(buf, sizeof buf, "DEF %s type=%u %ux%u groups=%zu pal=%s names=%s", l.c_str(), d.type,
                  d.width, d.height, d.groups.size(), palHex(d.palette).c_str(),
                  g16(reinterpret_cast<const uint8_t*>(nameBuf.data()), nameBuf.size()).c_str());
    lines.push_back(buf);
    for (const auto& g : d.groups) {
      for (size_t i = 0; i < g.offsets.size(); i++) {
        DefFrameInfo fi;
        std::vector<uint8_t> px;
        std::string e2;
        if (!d.frameInfoAt(g.id, int(i), fi, &e2)) {
          lines.push_back("ERR " + e.name + " " + e2);
          continue;
        }
        if (!d.decodeFrame(g.id, int(i), px, fi, &e2)) {
          lines.push_back("ERR " + e.name + " " + e2);
          continue;
        }
        frameTotal++;
        std::vector<uint8_t> rgba = defFrameRGBA(d, fi, px);
        std::snprintf(buf, sizeof buf,
                      "DEFFRAME %s g=%d i=%zu fmt=%u full=%dx%d w=%d h=%d l=%d t=%d px=%s rgba=%s",
                      l.c_str(), g.id, i, fi.format, fi.fullW, fi.fullH, fi.w, fi.h, fi.left, fi.top,
                      g16(px).c_str(), g16(rgba).c_str());
        lines.push_back(buf);
      }
    }
  }
  for (const auto& e : bm) {
    std::vector<uint8_t> raw;
    if (!lodReadEntry(bmData, e, raw, &err)) {
      lines.push_back("ERR " + e.name + " " + err);
      continue;
    }
    std::string l = lower(e.name);
    if (endsWith(l, ".pcx")) {
      PcxImage im;
      if (!pcxParse(raw.data(), raw.size(), im, &err)) {
        lines.push_back("ERR " + e.name + " " + err);
        continue;
      }
      pcxEntries++;
      std::string palStr = "-";
      if (im.bpp == 8) {
        std::vector<uint8_t> pb;
        pb.reserve(256 * 3);
        for (int i = 0; i < 256; i++) {
          pb.push_back(im.palette[size_t(i)][0]);
          pb.push_back(im.palette[size_t(i)][1]);
          pb.push_back(im.palette[size_t(i)][2]);
        }
        palStr = g16(pb);
      }
      std::vector<uint8_t> rgba = pcxRGBA(im, true);
      std::snprintf(buf, sizeof buf, "PCX %s bpp=%d %dx%d px=%s pal=%s rgba=%s", l.c_str(), im.bpp, im.w,
                    im.h, g16(im.pix).c_str(), palStr.c_str(), g16(rgba).c_str());
      lines.push_back(buf);
      continue;
    }
    if (endsWith(l, ".pal")) {
      Palette p;
      if (!palParseRIFF(raw.data(), raw.size(), p, &err)) {
        lines.push_back("ERR " + e.name + " " + err);
        continue;
      }
      palEntries++;
      std::snprintf(buf, sizeof buf, "PAL %s pal=%s", l.c_str(), palHex(p).c_str());
      lines.push_back(buf);
      continue;
    }
    std::snprintf(buf, sizeof buf, "LODBM %s %zu %s", l.c_str(), raw.size(), g16(raw).c_str());
    lines.push_back(buf);
  }
  std::sort(lines.begin(), lines.end());
  std::printf("summary def_entries=%d def_frames=%d pcx_entries=%d pal_entries=%d lines=%zu\n",
              defEntries, frameTotal, pcxEntries, palEntries, lines.size());
  for (const auto& s : lines) std::printf("%s\n", s.c_str());
  return 0;
}
