// SPDX-License-Identifier: GPL-2.0-or-later
// One receiver, session, camera and lighting setup per invocation.
// route phase side triangle material slot u0 v0 u1 v1 u2 v2 source frame flat
// Last three fields are eight hexadecimal digits each, RRGGBBAA.
#include "../../../src/editor/artist126/material/a126_material_comparison.h"

#include <charconv>
#include <iostream>
#include <sstream>
#include <tuple>

using namespace bl::artist126::material;

static bool pixel(std::istream &in, uint32_t &out) {
  std::string value;
  if (!(in >> value) || value.size() != 8) return false;
  const auto end = value.data() + value.size();
  const auto result = std::from_chars(value.data(), end, out, 16);
  return result.ec == std::errc{} && result.ptr == end;
}

int main() {
  using Key = std::tuple<std::string, std::string, std::string>;
  std::map<Key, Samples> captures;
  std::string line;
  while (std::getline(std::cin, line)) {
    std::istringstream in(line);
    std::string route, phase, side, id, extra;
    TriangleSample sample;
    if (!(in >> route >> phase >> side >> id >> sample.material >> sample.slot)) return 2;
    for (auto &uv : sample.uv) if (!(in >> uv)) return 2;
    if (!pixel(in, sample.source) || !pixel(in, sample.frame) || !pixel(in, sample.flat) ||
        (in >> extra) || !captures[{route, phase, side}].emplace(id, sample).second) return 2;
  }
  if (!std::cin.eof() || captures.size() != 24) return 2;
  for (const auto route : {"live", "baked", "modeled"}) {
    for (const auto phase : {"before", "swap", "save", "restart"}) {
      const auto &expected = captures[{route, phase, "reference"}];
      const auto &actual = captures[{route, phase, "observed"}];
      const auto error = compare_render(expected, actual);
      if (!error.empty()) {
        std::cerr << route << ' ' << phase << ' ' << error << '\n';
        return 1;
      }
    }
    const auto &before = captures[{route, "before", "observed"}];
    const auto &after = captures[{route, "swap", "observed"}];
    if (before.size() != after.size()) return 1;
    std::map<std::pair<int, std::string>, std::pair<int, std::string>> changes;
    for (const auto &[id, a] : before) {
      auto it = after.find(id);
      if (it == after.end()) return 1;
      const auto &b = it->second;
      const auto first = std::make_pair(a.slot, a.material), last = std::make_pair(b.slot, b.material);
      auto inserted = changes.emplace(first, last);
      if (inserted.first->second != last) return 1;
    }
    std::pair<int, std::string> a, b, c, d;
    int changed = 0;
    for (const auto &[first, last] : changes) {
      if (first == last) continue;
      if (changed++ == 0) a = first, b = last;
      else c = first, d = last;
    }
    if (changed != 2 || a.first == c.first || a.second == c.second) return 1;
    const bool slots = a.first == d.first && c.first == b.first;
    const bool materials = a.second == d.second && c.second == b.second;
    if (!(slots || materials) || (!slots && (a.first != b.first || c.first != d.first)) ||
        (!materials && (a.second != b.second || c.second != d.second))) return 1;
    for (const auto phase : {"save", "restart"})
      if (!compare_render(after, captures[{route, phase, "observed"}]).empty()) return 1;
  }
  return 0;
}
