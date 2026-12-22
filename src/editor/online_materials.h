// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <atomic>
#include <functional>
#include <string>
#include <vector>
#include <cstdint>

namespace bl { struct Recti; }
namespace bl::ui { class Context; }

namespace bl::online {
enum class Provider { Ambient, Haven, Commons };
struct File {
  std::string role, url;
  size_t bytes = 0;
};
struct Variant {
  unsigned side = 0;
  size_t bytes = 0;
  std::vector<File> files;
};
struct Tile {
  std::string id;
  std::vector<uint32_t> pixels;
  size_t bytes = 0;
  Provider provider = Provider::Ambient;
  std::string source, original, title;
  unsigned width = 0, height = 0;
  std::vector<Variant> offers;
  bool inspected = false;
  int choice = 0;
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
  std::string image;
  bool listed = false;  // Successful searches can have zero matches.
};
struct Catalog {
  std::string query, pending_query;
  int offset = 0, pending_offset = 0;
  Result page;
  void replace(ui::Context &u, Result result, bool canceled);
};
struct GridAction {
  int inspect = -1, download = -1;
  std::string source;
};
GridAction draw_results(ui::Context &u, const Recti &grid, Result &page, bool busy);
// Return the source chosen by the user. The catalog owns the browser launch.
std::string source_page_button(ui::Context &u, const Tile &tile, int x, int y, int width);
bool fits_memory(unsigned side, size_t bytes, uint64_t available);
// Provider constructs the canonical URL. Failure leaves the listing intact without pixels.
bool load_preview(Tile &tile, const std::string &approved_url, const Get &get);
Result browse(Provider provider, const std::string &query, int offset, const Get &get);
Result inspect(Tile tile, const Get &get);
Result acquire(const Tile &tile, size_t choice, const std::string &project, const Get &get,
               const std::atomic<bool> *cancel = nullptr);
Result search(const std::string &query, int offset, const Get &get);
Result download(const std::string &id, const std::string &project, const Get &get,
                const std::atomic<bool> *cancel = nullptr);
}  // namespace bl::online
