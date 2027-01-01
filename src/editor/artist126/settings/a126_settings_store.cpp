// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_settings_store.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <iterator>
#include <limits>
#include <utility>

namespace bl::artist126::settings {
namespace {

constexpr std::string_view project_header = "a126-settings-v1|P";
constexpr std::string_view local_header = "a126-settings-v1|L";
constexpr std::string_view end_marker = "|!";
constexpr std::size_t max_record_bytes = 4 * 1024 * 1024 - project_header.size() - end_marker.size();
constexpr std::size_t max_id_bytes = 4096;
constexpr std::size_t max_value_bytes = 64 * 1024;
constexpr std::size_t max_account_bytes = 256;

enum class ValueKind { Choice, Days, Resolution, Compression, Account, Layout };

struct Setting {
  Scope scope;
  std::string_view key;
  std::string_view default_value;
  // Keep the views inline. MSVC can lose the backing arrays of nested initializer lists.
  std::array<std::string_view, 5> choices;
  ValueKind kind = ValueKind::Choice;
};

constexpr Setting settings[] = {
  {Scope::Project, "deletion", "protected", {"protected", "two_way", "restore"}},
  {Scope::Project, "retention_days", "7", {}, ValueKind::Days},
  {Scope::Project, "lighting", "hybrid", {"hybrid", "blendity", "engine"}},
  {Scope::Project, "bake_timing", "smart", {"smart", "automatic", "manual"}},
  {Scope::Project, "performance", "balanced", {"balanced", "maximum", "efficient", "custom"}},
  {Scope::Project, "import_mode", "automatic", {"automatic", "enforce", "export_only"}},
  {Scope::Project, "placement", "blockout", {"blockout", "free", "editor"}},
  {Scope::Object, "history_count", "auto", {"auto", "1", "5", "10", "25"}},
  {Scope::Object, "instance_mode", "follow", {"follow", "frozen", "unlinked"}},
  {Scope::Object, "lighting", "", {"hybrid", "blendity", "engine"}},
  {Scope::Object, "preview", "simplified", {"simplified", "last", "full"}},
  {Scope::Object, "stairs", "automatic", {"automatic", "ramp", "steps", "hybrid", "mesh"}},
  {Scope::Object, "collision", "adaptive", {"adaptive", "continuous", "manual"}},
  {Scope::Material, "unsupported", "automatic", {"automatic", "ask", "editable"}},
  {Scope::Texture, "import_mode", "", {"automatic", "enforce", "export_only"}},
  {Scope::Texture, "resolution", "auto", {}, ValueKind::Resolution},
  {Scope::Texture, "format", "auto", {"auto", "png", "jpeg", "exr"}},
  {Scope::Texture, "compression", "auto", {}, ValueKind::Compression},
  {Scope::Repository, "commit", "all", {"all", "project", "feature"}},
  {Scope::Repository, "account", "", {}, ValueKind::Account},
  {Scope::Workspace, "mode", "simple", {"simple", "advanced"}},
  {Scope::Workspace, "layout", "", {}, ValueKind::Layout},
};

const Setting *find_setting(bool local, Scope scope, std::string_view id, std::string_view key)
{
  const bool local_scope = scope == Scope::Repository || scope == Scope::Workspace;
  if (local != local_scope || id.empty() != (scope == Scope::Project) || id.size() > max_id_bytes) return nullptr;

  const auto it = std::find_if(std::begin(settings), std::end(settings), [&](const Setting &setting) {
    return setting.scope == scope && setting.key == key;
  });
  return it == std::end(settings) ? nullptr : it;
}

bool decimal_in_range(std::string_view value, int minimum, int maximum)
{
  if (value.empty() || value.front() < '0' || value.front() > '9') return false;
  int number = 0;
  const char *end = value.data() + value.size();
  const auto parsed = std::from_chars(value.data(), end, number);
  return parsed.ec == std::errc{} && parsed.ptr == end && minimum <= number && number <= maximum;
}

bool valid_value(const Setting &setting, std::string_view value)
{
  if (value.size() > max_value_bytes) return false;
  switch (setting.kind) {
    case ValueKind::Choice:
      return !value.empty() &&  // Unused choice slots are empty.
             std::find(setting.choices.begin(), setting.choices.end(), value) != setting.choices.end();
    case ValueKind::Days:
      return decimal_in_range(value, 0, std::numeric_limits<int>::max());
    case ValueKind::Resolution:
      return value == "auto" || value == "original" || decimal_in_range(value, 1, std::numeric_limits<int>::max());
    case ValueKind::Compression:
      return value == "auto" || decimal_in_range(value, 0, 100);
    case ValueKind::Account:
      return value.size() <= max_account_bytes && std::none_of(value.begin(), value.end(), [](unsigned char c) {
        return c <= ' ' || c == 0x7f;
      });
    case ValueKind::Layout:
      return true;
  }
  return false;
}

void append_hex(std::string &out, std::string_view bytes)
{
  constexpr char digits[] = "0123456789abcdef";
  for (unsigned char byte : bytes) {
    out.push_back(digits[byte >> 4]);
    out.push_back(digits[byte & 15]);
  }
}

int hex_digit(char digit)
{
  if (digit >= '0' && digit <= '9') return digit - '0';
  if (digit >= 'a' && digit <= 'f') return digit - 'a' + 10;
  return -1;
}

bool read_hex(std::string_view field, std::size_t max_bytes, std::string &out)
{
  if (field.size() % 2 != 0 || field.size() / 2 > max_bytes) return false;
  out.reserve(field.size() / 2);
  for (std::size_t i = 0; i < field.size(); i += 2) {
    int high = hex_digit(field[i]);
    int low = hex_digit(field[i + 1]);
    if (high < 0 || low < 0) return false;
    out.push_back(static_cast<char>((high << 4) | low));
  }
  return true;
}

std::size_t record_size(std::string_view id, std::string_view key, std::string_view value)
{
  // |S:<hex id>:<key>:<hex value>
  return 5 + 2 * id.size() + key.size() + 2 * value.size();
}

}  // namespace

Store::Store(bool local) : local_(local) {}

bool Store::set(Scope scope, std::string_view id, std::string_view key, std::string_view value)
{
  const Setting *setting = find_setting(local_, scope, id, key);
  if (!setting || !valid_value(*setting, value)) return false;

  Key address(scope, id, key);
  auto existing = entries_.find(address);
  const std::size_t previous_size = existing == entries_.end() ? 0 : record_size(id, key, existing->second);
  const std::size_t committed_bytes = record_bytes_ - previous_size;
  const std::size_t new_size = record_size(id, key, value);
  if (new_size > max_record_bytes - committed_bytes) return false;

  if (existing == entries_.end()) entries_.emplace(std::move(address), value);
  else existing->second.assign(value);
  record_bytes_ = committed_bytes + new_size;
  return true;
}

bool Store::reset(Scope scope, std::string_view id, std::string_view key)
{
  if (!find_setting(local_, scope, id, key)) return false;
  auto existing = entries_.find(Key(scope, id, key));
  if (existing != entries_.end()) {
    record_bytes_ -= record_size(id, key, existing->second);
    entries_.erase(existing);
  }
  return true;
}

bool Store::has_override(Scope scope, std::string_view id, std::string_view key) const
{
  return find_setting(local_, scope, id, key) &&
         entries_.find(Key(scope, id, key)) != entries_.end();
}

std::string Store::get(Scope scope, std::string_view id, std::string_view key) const
{
  const Setting *setting = find_setting(local_, scope, id, key);
  if (!setting) return {};
  const auto existing = entries_.find(Key(scope, id, key));
  if (existing != entries_.end()) return existing->second;
  if (scope == Scope::Object && key == "lighting") return get(Scope::Project, "", key);
  return std::string(setting->default_value);
}

std::string Store::save() const
{
  const auto header = local_ ? local_header : project_header;
  std::string out;
  out.reserve(header.size() + record_bytes_ + end_marker.size());
  out.append(header);
  for (const auto &[address, value] : entries_) {
    const auto &[scope, id, key] = address;
    out.push_back('|');
    out.push_back(static_cast<char>(scope));
    out.push_back(':');
    append_hex(out, id);
    out.push_back(':');
    out.append(key);
    out.push_back(':');
    append_hex(out, value);
  }
  out.append(end_marker);
  return out;
}

bool Store::load(std::string_view payload)
{
  if (payload.empty()) {
    entries_.clear();
    record_bytes_ = 0;
    return true;
  }

  const auto header = local_ ? local_header : project_header;
  const std::size_t framing_size = header.size() + end_marker.size();
  if (payload.size() < framing_size || payload.size() > framing_size + max_record_bytes ||
      payload.substr(0, header.size()) != header ||
      payload.substr(payload.size() - end_marker.size()) != end_marker) return false;

  payload.remove_prefix(header.size());
  payload.remove_suffix(end_marker.size());

  Store candidate(local_);
  while (!payload.empty()) {
    if (payload.front() != '|') return false;
    payload.remove_prefix(1);
    const auto next = payload.find('|');
    const auto record = payload.substr(0, next);
    payload.remove_prefix(record.size());

    if (record.size() < 4 || record[1] != ':') return false;
    const auto id_end = record.find(':', 2);
    if (id_end == std::string_view::npos) return false;
    const auto key_end = record.find(':', id_end + 1);
    if (key_end == std::string_view::npos) return false;

    std::string id, value;
    if (!read_hex(record.substr(2, id_end - 2), max_id_bytes, id) ||
        !read_hex(record.substr(key_end + 1), max_value_bytes, value)) return false;

    const auto scope = static_cast<Scope>(record.front());
    const auto key = record.substr(id_end + 1, key_end - id_end - 1);
    const auto count = candidate.entries_.size();
    if (!candidate.set(scope, id, key, value) || candidate.entries_.size() == count) return false;
  }

  entries_.swap(candidate.entries_);
  record_bytes_ = candidate.record_bytes_;
  return true;
}

}  // namespace bl::artist126::settings
