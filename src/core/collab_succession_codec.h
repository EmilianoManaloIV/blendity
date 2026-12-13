// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace bl::collab::succession_wire {
// One framed snapshot includes complete reachable history. Refuse larger projects
// before enabling succession; packet overhead remains below the peer wire limit.
constexpr size_t bundle_limit = 16u << 20;
constexpr size_t packet_limit = bundle_limit + 1024;
constexpr size_t history_limit = 16384;
inline std::string integer(uint64_t n) {
  std::string out(8, '\0');
  for (int i = 7; i >= 0; --i, n >>= 8) out[i] = static_cast<char>(n & 255);
  return out;
}
inline bool number(const std::string &s, uint64_t &out) {
  if (s.size() != 8) return false;
  out = 0;
  for (unsigned char c : s) out = (out << 8) | c;
  return true;
}
inline bool field(std::string &out, const std::string &s, size_t limit) {
  if (out.size() > limit || limit - out.size() < 4 || s.size() > limit - out.size() - 4) return false;
  uint32_t n = static_cast<uint32_t>(s.size());
  for (int i : {24, 16, 8, 0}) out.push_back(static_cast<char>((n >> i) & 255));
  out += s;
  return true;
}
struct Reader {
  const std::string &bytes;
  size_t at = 0;
  bool take(std::string &s, size_t limit) {
    if (bytes.size() - at < 4) return false;
    uint32_t n = 0;
    for (int i = 0; i < 4; ++i) n = (n << 8) | static_cast<unsigned char>(bytes[at++]);
    if (n > limit || n > bytes.size() - at) return false;
    s.assign(bytes, at, n);
    at += n;
    return true;
  }
  bool done() const { return at == bytes.size(); }
};
} // namespace bl::collab::succession_wire
