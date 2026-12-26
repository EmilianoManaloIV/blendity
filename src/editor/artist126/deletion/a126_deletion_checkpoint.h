// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "a126_deletion_source.h"
#include <charconv>

namespace bl::artist126::deletion::detail {

inline bool token(std::string_view value)
{
  if (value.empty() || value.size() > 128) return false;
  for (char c : value) {
    if (!(c >= 'a' && c <= 'z') && !(c >= 'A' && c <= 'Z') &&
        !(c >= '0' && c <= '9') && c != '-' && c != '_')
      return false;
  }
  return true;
}

inline bool positive(std::string_view text, uint64_t &value)
{
  if (text.empty() || text.front() < '1' || text.front() > '9') return false;
  auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
  return error == std::errc{} && end == text.data() + text.size();
}

inline std::string row_key(const Key &key)
{
  return key.project + '\t' + key.branch + '\t' + key.scene + '\t' + key.destination +
         '\t' + key.owner + '\t';
}

inline Key read_key(const std::vector<std::string_view> &fields)
{
  return {std::string(fields[0]), std::string(fields[1]), std::string(fields[2]),
          std::string(fields[3]), std::string(fields[4])};
}

inline std::vector<std::string_view> split_row(std::string_view row)
{
  std::vector<std::string_view> fields;
  while (true) {
    const size_t separator = row.find('\t');
    fields.push_back(row.substr(0, separator));
    if (separator == std::string_view::npos) return fields;
    row.remove_prefix(separator + 1);
  }
}

template<typename ReadRow>
bool read_checkpoint(std::string_view bytes, std::string_view header, const ReadRow &read)
{
  if (bytes.empty()) return true;
  if (bytes.substr(0, header.size()) != header) return false;
  bytes.remove_prefix(header.size());
  while (bytes != "END\n") {
    const auto end = bytes.find('\n');
    if (end == std::string_view::npos || !read(split_row(bytes.substr(0, end)))) return false;
    bytes.remove_prefix(end + 1);
  }
  return true;
}

struct CommitScope {
  explicit CommitScope(bool &committing) : committing(committing) { committing = true; }
  ~CommitScope() { committing = false; }
  bool &committing;
};

}  // namespace bl::artist126::deletion::detail
