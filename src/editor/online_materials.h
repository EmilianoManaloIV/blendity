// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <atomic>
#include <functional>
#include <string>
#include <vector>
#include <cstdint>

namespace bl::online {
struct Tile {
  std::string id;
  std::vector<uint32_t> pixels;
  size_t bytes = 0;
};
struct Reply {
  int status = 0;
  std::string body, redirect;
};
using Get = std::function<Reply(const std::string &, size_t)>;
struct Result {
  std::string message, material;
  std::vector<Tile> tiles;
  bool more = false;
};
Result search(const std::string &query, int offset, const Get &get);
Result download(const std::string &id, const std::string &project, const Get &get,
                const std::atomic<bool> *cancel = nullptr);
}  // namespace bl::online
