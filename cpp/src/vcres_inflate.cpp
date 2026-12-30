// vcres_inflate.cpp — clean-room RFC 1950 (zlib) / RFC 1951 (deflate)
// decompressor, written from the specification only (zero dependencies).
#include "vcres/inflate.hpp"

namespace vcres {

namespace {

struct BitReader {
  const uint8_t* d;
  size_t n;
  size_t pos = 0;  // byte position
  uint64_t bitbuf = 0;
  int bitcnt = 0;
  bool bad = false;

  BitReader(const uint8_t* data, size_t len) : d(data), n(len) {}

  uint32_t bits(int k) {
    while (bitcnt < k) {
      if (pos >= n) {
        bad = true;
        return 0;
      }
      bitbuf |= uint64_t(d[pos++]) << bitcnt;
      bitcnt += 8;
    }
    uint32_t v = uint32_t(bitbuf & ((k == 32) ? 0xFFFFFFFFu : ((1u << k) - 1u)));
    bitbuf >>= k;
    bitcnt -= k;
    return v;
  }
  void alignByte() {
    int drop = bitcnt % 8;
    bitbuf >>= drop;
    bitcnt -= drop;
  }
  uint32_t byte() {
    // only valid after alignByte
    if (bitcnt >= 8) {
      uint32_t v = uint32_t(bitbuf & 0xFF);
      bitbuf >>= 8;
      bitcnt -= 8;
      return v;
    }
    if (pos >= n) {
      bad = true;
      return 0;
    }
    return d[pos++];
  }
};

struct Huff {
  int counts[16];
  int symbols[320];
  int n;
  // fast decode: canonical decode loop is fine for our sizes (few MB)
  bool build(const uint8_t* lengths, int num) {
    for (int i = 0; i < 16; i++) counts[i] = 0;
    for (int i = 0; i < num; i++) {
      if (lengths[i] > 15) return false;
      counts[lengths[i]]++;
    }
    counts[0] = 0;
    int offs[16];
    offs[1] = 0;
    for (int i = 1; i < 15; i++) offs[i + 1] = offs[i] + counts[i];
    n = num;
    for (int i = 0; i < num; i++) {
      if (lengths[i] != 0) symbols[offs[lengths[i]]++] = i;
    }
    return true;
  }
  int decode(BitReader& br) const {
    int code = 0;
    int first = 0;
    int index = 0;
    for (int len = 1; len <= 15; len++) {
      code |= int(br.bits(1));
      if (br.bad) return -1;
      int count = counts[len];
      if (code - count < first) return symbols[index + (code - first)];
      index += count;
      first += count;
      first <<= 1;
      code <<= 1;
    }
    return -1;
  }
};

bool inflateStream(BitReader& br, std::vector<uint8_t>& out) {
  int bfinal = 0;
  do {
    bfinal = int(br.bits(1));
    int btype = int(br.bits(2));
    if (br.bad) return false;
    if (btype == 0) {
      br.alignByte();
      uint32_t len = br.byte() | (br.byte() << 8);
      uint32_t nlen = br.byte() | (br.byte() << 8);
      if (br.bad) return false;
      if ((len ^ 0xFFFFu) != nlen) return false;
      for (uint32_t i = 0; i < len; i++) {
        uint32_t b = br.byte();
        if (br.bad) return false;
        out.push_back(uint8_t(b));
      }
    } else if (btype == 1 || btype == 2) {
      static const int lenBase[29] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                                      31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
      static const int lenExtra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
                                       2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
      static const int distBase[30] = {1,    2,    3,    4,    5,    7,    9,     13,    17,    25,
                                       33,   49,   65,   97,   129,  193,  257,   385,   513,   769,
                                       1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
      static const int distExtra[30] = {0, 0, 0, 0, 1, 1, 2, 2,  3,  3,  4,  4,  5,  5,  6,
                                        6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
      Huff lit, dist;
      if (btype == 1) {
        uint8_t ll[288], dl[30];
        for (int i = 0; i < 144; i++) ll[i] = 8;
        for (int i = 144; i < 256; i++) ll[i] = 9;
        for (int i = 256; i < 280; i++) ll[i] = 7;
        for (int i = 280; i < 288; i++) ll[i] = 8;
        for (int i = 0; i < 30; i++) dl[i] = 5;
        if (!lit.build(ll, 288) || !dist.build(dl, 30)) return false;
      } else {
        int hlit = int(br.bits(5)) + 257;
        int hdist = int(br.bits(5)) + 1;
        int hclen = int(br.bits(4)) + 4;
        if (br.bad || hlit > 286 || hdist > 30) return false;
        static const int order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
        uint8_t clen[19] = {0};
        for (int i = 0; i < hclen; i++) clen[order[i]] = uint8_t(br.bits(3));
        if (br.bad) return false;
        Huff clh;
        if (!clh.build(clen, 19)) return false;
        uint8_t lens[320];
        int idx = 0;
        while (idx < hlit + hdist) {
          int sym = clh.decode(br);
          if (sym < 0) return false;
          if (sym < 16) {
            lens[idx++] = uint8_t(sym);
          } else if (sym == 16) {
            if (idx == 0) return false;
            int rep = int(br.bits(2)) + 3;
            uint8_t prev = lens[idx - 1];
            while (rep-- > 0 && idx < hlit + hdist) lens[idx++] = prev;
          } else if (sym == 17) {
            int rep = int(br.bits(3)) + 3;
            while (rep-- > 0 && idx < hlit + hdist) lens[idx++] = 0;
          } else {
            int rep = int(br.bits(7)) + 11;
            while (rep-- > 0 && idx < hlit + hdist) lens[idx++] = 0;
          }
          if (br.bad) return false;
        }
        if (!lit.build(lens, hlit) || !dist.build(lens + hlit, hdist)) return false;
      }
      for (;;) {
        int sym = lit.decode(br);
        if (sym < 0) return false;
        if (sym < 256) {
          out.push_back(uint8_t(sym));
        } else if (sym == 256) {
          break;
        } else {
          int li = sym - 257;
          if (li >= 29) return false;
          int length = lenBase[li] + int(br.bits(lenExtra[li]));
          int ds = dist.decode(br);
          if (ds < 0 || ds >= 30) return false;
          int distance = distBase[ds] + int(br.bits(distExtra[ds]));
          if (br.bad) return false;
          if (distance > int(out.size())) return false;
          size_t start = out.size() - size_t(distance);
          for (int k = 0; k < length; k++) out.push_back(out[start + k]);
        }
      }
    } else {
      return false;
    }
  } while (!bfinal);
  return true;
}

uint32_t adler32(const uint8_t* d, size_t n) {
  uint32_t a = 1, b = 0;
  for (size_t i = 0; i < n; i++) {
    a = (a + d[i]) % 65521;
    b = (b + a) % 65521;
  }
  return (b << 16) | a;
}

}  // namespace

bool inflateRaw(const uint8_t* data, size_t len, std::vector<uint8_t>& out, std::string* err) {
  out.clear();
  BitReader br(data, len);
  if (!inflateStream(br, out)) {
    if (err) *err = "inflate: bad deflate stream";
    return false;
  }
  return true;
}

bool inflateZlib(const uint8_t* data, size_t len, std::vector<uint8_t>& out, std::string* err) {
  out.clear();
  if (len < 6) {
    if (err) *err = "inflate: zlib stream too short";
    return false;
  }
  uint32_t cmf = data[0];
  uint32_t flg = data[1];
  if ((cmf & 0x0F) != 8) {
    if (err) *err = "inflate: not a deflate zlib stream";
    return false;
  }
  if (((cmf << 8) | flg) % 31 != 0) {
    if (err) *err = "inflate: bad zlib header check";
    return false;
  }
  if (flg & 0x20) {
    if (err) *err = "inflate: preset dictionary unsupported";
    return false;
  }
  BitReader br(data + 2, len - 2);
  if (!inflateStream(br, out)) {
    if (err) *err = "inflate: bad deflate stream";
    return false;
  }
  br.alignByte();
  // adler32 trailer: last 4 bytes of the stream (byte reader may hold them)
  uint8_t trailer[4];
  int have = 0;
  while (have < 4 && br.bitcnt >= 8) {
    trailer[have++] = uint8_t(br.byte());
  }
  for (; have < 4; have++) {
    if (br.pos >= br.n) {
      if (err) *err = "inflate: missing adler32 trailer";
      return false;
    }
    trailer[have] = br.d[br.pos++];
  }
  uint32_t want = (uint32_t(trailer[0]) << 24) | (uint32_t(trailer[1]) << 16) |
                  (uint32_t(trailer[2]) << 8) | uint32_t(trailer[3]);
  uint32_t got = adler32(out.data(), out.size());
  if (want != got) {
    if (err) *err = "inflate: adler32 mismatch";
    return false;
  }
  return true;
}

}  // namespace vcres
