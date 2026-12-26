// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "LinkCatalogWire.h"
#include <filesystem>
#include <fstream>

namespace blendity_link::project126 {
namespace fs = std::filesystem;

// One writer per scope. A crash may leave a lock for inspection. Never promote
// staging bytes on open or replace edited/shared data after a failed check.
inline bool read_catalog(const fs::path& file, std::string& bytes) {
  std::error_code ec;
  for (auto dir = file.parent_path(); !dir.empty() && dir != dir.root_path(); dir = dir.parent_path())
    if (fs::symlink_status(dir,ec).type() != fs::file_type::directory || ec) return false;
  auto type = fs::symlink_status(file,ec).type();
  bytes.clear();
  if (type == fs::file_type::not_found) return true;
  if (ec || type != fs::file_type::regular || fs::hard_link_count(file,ec) != 1 || ec) return false;
  auto size = fs::file_size(file,ec);
  if (ec || !size || size > Catalog::limit + 40) return false;
  std::ifstream in(file,std::ios::binary);
  bytes.resize(size_t(size));
  return in.read(bytes.data(),std::streamsize(size)) && in.peek() == std::char_traits<char>::eof();
}

template<class Current>
bool commit_catalog(const fs::path& file, const std::string& before, const std::string& after, Current current) {
  std::error_code ec;
  auto lock = file;
  lock += ".writing";
  std::string original;
  if (after.empty() || after.size() > Catalog::limit + 40 || !read_catalog(file,original) ||
      original != before || !fs::create_directory(lock,ec)) return false;
  auto pending = lock / "pending";
  std::ofstream out(pending,std::ios::binary);
  out.write(after.data(),std::streamsize(after.size()));
  out.close();
  std::string check;
  bool good = out && read_catalog(pending,check) && check == after &&
              read_catalog(file,original) && original == before && current();
  if (good) {
    fs::rename(pending,file,ec);
    good = !ec;
  }
  if (!good) fs::remove(pending,ec);
  fs::remove(lock,ec);
  return good;
}
} // namespace blendity_link::project126
