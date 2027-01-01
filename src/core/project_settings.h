// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstddef>
#include <map>
#include <string>
#include <string_view>

namespace bl::project_settings {

// ADR 0223 project records. Only explicit choices are saved. Unknown records stay opaque.
class Store {
 public:
  Store();
  bool load(std::string_view bytes);
  std::string save() const;
  // A write requires a successful read of the same folder and unchanged on-disk bytes.
  bool read(const std::string &project_dir);
  bool write(const std::string &project_dir);

  std::string get(std::string_view key) const;
  bool has_override(std::string_view key) const;
  bool set(std::string_view key, std::string_view value);
  bool reset(std::string_view key);

  // Pass this subset through the 1.2.6 editor store when editing a legacy setting.
  std::string legacy_payload() const;
  bool replace_legacy(std::string_view bytes);

 private:
  std::string serialize(bool legacy_only) const;
  std::map<std::string, std::string> records_;  // scope:hex-id:key -> decoded bytes
  std::size_t bytes_;
  std::string folder_, original_;
};

}  // namespace bl::project_settings
