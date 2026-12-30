// vcres/sha256.hpp — clean-room SHA-256 (FIPS 180-4), zero dependencies.
#ifndef VCRES_SHA256_HPP
#define VCRES_SHA256_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace vcres {

// sha256 returns the lowercase hex digest of data (64 chars).
std::string sha256Hex(const uint8_t* data, size_t len);
std::string sha256Hex(const std::string& s);
std::string sha256Hex(const std::vector<uint8_t>& v);

}  // namespace vcres

#endif  // VCRES_SHA256_HPP
