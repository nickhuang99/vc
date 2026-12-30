// dual driver for vcres_sha256.cpp + vcres_inflate.cpp: deterministic output
// covering SHA-256 digests and stored-block zlib/deflate round trips.
#include <cstdio>
#include <string>
#include <vector>

#include "vcres/inflate.hpp"
#include "vcres/sha256.hpp"

using namespace vcres;

static std::vector<uint8_t> zlibStored(const std::string& payload) {
  std::vector<uint8_t> out;
  out.push_back(0x78);
  out.push_back(0x9c);
  out.push_back(0x01);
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

int main() {
  std::string s1 = sha256Hex("abc");
  std::string s2 = sha256Hex(std::string(1000, 'x'));
  std::string payload;
  for (int i = 0; i < 200; i++) payload.push_back(char('a' + (i % 26)));
  auto z = zlibStored(payload);
  std::vector<uint8_t> out;
  std::string err;
  bool ok1 = inflateZlib(z.data(), z.size(), out, &err);
  bool eq1 = ok1 && std::string(out.begin(), out.end()) == payload;
  std::vector<uint8_t> raw;
  bool ok2 = inflateRaw(z.data() + 2, z.size() - 6, raw, &err);
  bool eq2 = ok2 && std::string(raw.begin(), raw.end()) == payload;
  std::vector<uint8_t> bad = z;
  bad[10] ^= 0xFF;
  std::vector<uint8_t> tmp;
  bool ok3 = inflateZlib(bad.data(), bad.size(), tmp, &err);
  std::printf("sha abc=%s\nsha x1000=%s\nzlib=%d/%d raw=%d/%d corrupt_ok=%d payload_sha=%s\n",
              s1.c_str(), s2.c_str(), ok1 ? 1 : 0, eq1 ? 1 : 0, ok2 ? 1 : 0, eq2 ? 1 : 0,
              ok3 ? 1 : 0, sha256Hex(payload).c_str());
  return 0;
}
