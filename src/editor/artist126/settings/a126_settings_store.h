// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstddef>
#include <map>
#include <string>
#include <string_view>
#include <tuple>

namespace bl::artist126::settings {

enum class Scope : char {
  Project = 'P',
  Repository = 'R',
  Workspace = 'W',
  Material = 'M',
  Object = 'O',
  Texture = 'T',
};

class Store {
 public:
  // A local store holds only repository and workspace settings.
  explicit Store(bool local = false);
  Store(const Store &) = default;
  Store &operator=(const Store &) = default;

  // Project queries use an empty ID. All other scopes require a stable ID.
  bool set(Scope scope, std::string_view id, std::string_view key, std::string_view value);
  bool reset(Scope scope, std::string_view id, std::string_view key);
  bool has_override(Scope scope, std::string_view id, std::string_view key) const;
  // Returns the resolved value, or an empty string for an invalid query.
  std::string get(Scope scope, std::string_view id, std::string_view key) const;

  std::string save() const;
  // An empty legacy payload resets the store. Invalid payloads leave it unchanged.
  bool load(std::string_view payload);

 private:
  using Key = std::tuple<Scope, std::string, std::string>;
  std::map<Key, std::string> entries_;
  std::size_t record_bytes_ = 0;
  bool local_;
};

}  // namespace bl::artist126::settings
