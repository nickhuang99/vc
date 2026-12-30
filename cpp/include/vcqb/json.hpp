// vcqb/json.hpp — minimal zero-dependency JSON reader (clean-room, C++17).
//
// Only what the Quick Battle scenario parser needs: objects (key order
// preserved, last duplicate wins like Go's map decode), arrays, strings with
// the standard escapes, numbers kept as raw text (so int vs uint64 vs double
// conversions are decided by the caller), booleans and null.
#ifndef VCQB_JSON_HPP
#define VCQB_JSON_HPP

#include <cmath>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace vcqb {

class Json {
 public:
  enum Type { Null, Bool, Number, String, Array, Object };

  Type type = Null;
  bool b = false;
  std::string text;  // string value, or raw number lexeme
  std::vector<Json> arr;
  std::vector<std::pair<std::string, Json>> obj;

  bool isNull() const { return type == Null; }
  bool isObject() const { return type == Object; }
  bool isArray() const { return type == Array; }
  bool isString() const { return type == String; }
  bool isNumber() const { return type == Number; }
  bool isBool() const { return type == Bool; }

  // find returns the LAST member with that key (Go's map decode: last wins),
  // or nullptr.
  const Json* find(const std::string& key) const {
    const Json* hit = nullptr;
    for (const auto& kv : obj) {
      if (kv.first == key) hit = &kv.second;
    }
    return hit;
  }
  bool has(const std::string& key) const { return find(key) != nullptr; }

  double asDouble() const {
    if (type != Number) throw std::runtime_error("json: not a number");
    return std::strtod(text.c_str(), nullptr);
  }
  long long asInt() const {
    if (type != Number) throw std::runtime_error("json: not a number");
    return std::strtoll(text.c_str(), nullptr, 10);
  }
  unsigned long long asUInt() const {
    if (type != Number) throw std::runtime_error("json: not a number");
    return std::strtoull(text.c_str(), nullptr, 10);
  }
  const std::string& asString() const {
    if (type != String) throw std::runtime_error("json: not a string");
    return text;
  }
  bool asBool() const {
    if (type != Bool) throw std::runtime_error("json: not a bool");
    return b;
  }
};

namespace json_detail {

struct Parser {
  const std::string& src;
  size_t i = 0;
  explicit Parser(const std::string& s) : src(s) {}

  [[noreturn]] void fail(const std::string& msg) const {
    throw std::runtime_error("json: " + msg + " at offset " + std::to_string(i));
  }
  void skipWs() {
    while (i < src.size()) {
      char c = src[i];
      if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
        i++;
      } else {
        break;
      }
    }
  }
  bool eof() const { return i >= src.size(); }

  Json parseValue() {
    skipWs();
    if (eof()) fail("unexpected end of input");
    char c = src[i];
    switch (c) {
      case '{': return parseObject();
      case '[': return parseArray();
      case '"': {
        Json j;
        j.type = Json::String;
        j.text = parseString();
        return j;
      }
      case 't': expect("true"); {
        Json j;
        j.type = Json::Bool;
        j.b = true;
        return j;
      }
      case 'f': expect("false"); {
        Json j;
        j.type = Json::Bool;
        j.b = false;
        return j;
      }
      case 'n': expect("null"); {
        Json j;
        j.type = Json::Null;
        return j;
      }
      default: return parseNumber();
    }
  }

  void expect(const char* kw) {
    size_t n = 0;
    while (kw[n] != '\0') n++;
    if (src.compare(i, n, kw) != 0) fail(std::string("expected ") + kw);
    i += n;
  }

  static void appendUtf8(std::string& out, unsigned cp) {
    if (cp < 0x80) {
      out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
      out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
      out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
      out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
      out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
      out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
      out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
      out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
      out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
      out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
  }

  unsigned parseHex4() {
    if (i + 4 > src.size()) fail("bad \\u escape");
    unsigned v = 0;
    for (int k = 0; k < 4; k++) {
      char c = src[i++];
      v <<= 4;
      if (c >= '0' && c <= '9') v |= static_cast<unsigned>(c - '0');
      else if (c >= 'a' && c <= 'f') v |= static_cast<unsigned>(c - 'a' + 10);
      else if (c >= 'A' && c <= 'F') v |= static_cast<unsigned>(c - 'A' + 10);
      else fail("bad \\u hex digit");
    }
    return v;
  }

  std::string parseString() {
    if (src[i] != '"') fail("expected string");
    i++;
    std::string out;
    while (true) {
      if (eof()) fail("unterminated string");
      char c = src[i++];
      if (c == '"') break;
      if (c != '\\') {
        out.push_back(c);
        continue;
      }
      if (eof()) fail("unterminated escape");
      char e = src[i++];
      switch (e) {
        case '"': out.push_back('"'); break;
        case '\\': out.push_back('\\'); break;
        case '/': out.push_back('/'); break;
        case 'b': out.push_back('\b'); break;
        case 'f': out.push_back('\f'); break;
        case 'n': out.push_back('\n'); break;
        case 'r': out.push_back('\r'); break;
        case 't': out.push_back('\t'); break;
        case 'u': {
          unsigned cp = parseHex4();
          if (cp >= 0xD800 && cp <= 0xDBFF) {
            if (i + 2 <= src.size() && src[i] == '\\' && src[i + 1] == 'u') {
              i += 2;
              unsigned lo = parseHex4();
              if (lo >= 0xDC00 && lo <= 0xDFFF) {
                cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
              }
            }
          }
          appendUtf8(out, cp);
          break;
        }
        default: fail("bad escape character");
      }
    }
    return out;
  }

  Json parseNumber() {
    size_t start = i;
    if (!eof() && src[i] == '-') i++;
    size_t digits = 0;
    while (!eof() && src[i] >= '0' && src[i] <= '9') {
      i++;
      digits++;
    }
    if (digits == 0) fail("bad number");
    if (!eof() && src[i] == '.') {
      i++;
      size_t frac = 0;
      while (!eof() && src[i] >= '0' && src[i] <= '9') {
        i++;
        frac++;
      }
      if (frac == 0) fail("bad number fraction");
    }
    if (!eof() && (src[i] == 'e' || src[i] == 'E')) {
      i++;
      if (!eof() && (src[i] == '+' || src[i] == '-')) i++;
      size_t exp = 0;
      while (!eof() && src[i] >= '0' && src[i] <= '9') {
        i++;
        exp++;
      }
      if (exp == 0) fail("bad number exponent");
    }
    Json j;
    j.type = Json::Number;
    j.text = src.substr(start, i - start);
    return j;
  }

  Json parseArray() {
    Json j;
    j.type = Json::Array;
    i++;  // '['
    skipWs();
    if (!eof() && src[i] == ']') {
      i++;
      return j;
    }
    while (true) {
      j.arr.push_back(parseValue());
      skipWs();
      if (eof()) fail("unterminated array");
      if (src[i] == ',') {
        i++;
        continue;
      }
      if (src[i] == ']') {
        i++;
        break;
      }
      fail("expected , or ] in array");
    }
    return j;
  }

  Json parseObject() {
    Json j;
    j.type = Json::Object;
    i++;  // '{'
    skipWs();
    if (!eof() && src[i] == '}') {
      i++;
      return j;
    }
    while (true) {
      skipWs();
      if (eof() || src[i] != '"') fail("expected object key");
      std::string key = parseString();
      skipWs();
      if (eof() || src[i] != ':') fail("expected :");
      i++;
      Json val = parseValue();
      j.obj.push_back(std::make_pair(key, val));
      skipWs();
      if (eof()) fail("unterminated object");
      if (src[i] == ',') {
        i++;
        continue;
      }
      if (src[i] == '}') {
        i++;
        break;
      }
      fail("expected , or } in object");
    }
    return j;
  }
};

}  // namespace json_detail

inline Json parseJson(const std::string& src) {
  json_detail::Parser p(src);
  Json v = p.parseValue();
  p.skipWs();
  if (!p.eof()) p.fail("trailing data after document");
  return v;
}

}  // namespace vcqb

#endif  // VCQB_JSON_HPP
