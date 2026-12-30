// vcres/inflate.hpp — clean-room zlib/deflate decompressor (RFC 1950/1951),
// zero dependencies (no zlib headers, no third-party code).
#ifndef VCRES_INFLATE_HPP
#define VCRES_INFLATE_HPP

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace vcres {

// inflateZlib decompresses a zlib stream (2-byte header + deflate + adler32).
// Returns true on success.
bool inflateZlib(const uint8_t* data, size_t len, std::vector<uint8_t>& out, std::string* err);

// inflateRaw decompresses a bare deflate stream (no zlib header).
bool inflateRaw(const uint8_t* data, size_t len, std::vector<uint8_t>& out, std::string* err);

}  // namespace vcres

#endif  // VCRES_INFLATE_HPP
