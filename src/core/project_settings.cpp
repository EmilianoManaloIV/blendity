// SPDX-License-Identifier: GPL-2.0-or-later
#include "project_settings.h"
#include "project_files.h"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <limits>
#include <utility>

namespace bl::project_settings {
namespace {
using View = std::string_view;
constexpr View header = "a126-settings-v1|P";
constexpr View end = "|!";
constexpr size_t max_bytes = 4 * 1024 * 1024;

enum class Kind { Text, Days, Budget, Resolution, Compression, Choice };
struct Field {
  View key, fallback;
  Kind kind = Kind::Text;
  View choices = {};
  bool legacy = false;
};

constexpr Field fields[] = {
    {"deletion", "protected", Kind::Choice, "protected two_way restore", true},
    {"retention_days", "7", Kind::Days, {}, true},
    {"lighting", "hybrid", Kind::Choice, "hybrid blendity engine", true},
    {"bake_timing", "smart", Kind::Choice, "smart automatic manual", true},
    {"performance", "balanced", Kind::Choice, "balanced maximum efficient custom", true},
    {"placement", "blockout", Kind::Choice, "blockout free editor", true},
    {"template", ""}, {"renderer", ""}, {"target_platform", ""}, {"preferred_version", ""},
    {"history_budget_bytes", "0", Kind::Budget},
    {"history_storage", "local", Kind::Choice, "local project engine"},
    {"backup_failure", "retry", Kind::Choice, "retry ask pause"},
    {"import_mode", "automatic", Kind::Choice, "automatic enforce export_only", true},
    {"reference_deletion", "recover", Kind::Choice, "recover keep review"},
    {"reference_retention_days", "7", Kind::Days},
    {"reference_layer", ""}, {"reference_collection", ""}, {"reference_prefab", ""},
    {"reference_visibility", "all", Kind::Choice, "all visible hidden"},
    {"texture_resolution", "", Kind::Resolution}, {"texture_format", ""},
    {"texture_compression", "", Kind::Compression},
    {"normal_resolution", "", Kind::Resolution}, {"normal_format", ""},
    {"normal_compression", "", Kind::Compression},
    {"material_resolution", "", Kind::Resolution}, {"material_format", ""},
    {"material_compression", "", Kind::Compression},
    {"mesh_format", "", Kind::Choice, "obj fbx glb gltf stl ply usda"},
    {"animation_format", "", Kind::Choice, "glb gltf"},
    {"render_format", "", Kind::Choice, "png jpeg hdr exr"},
    {"lightmap_resolution", "", Kind::Resolution}, {"lightmap_format", ""},
    {"lightmap_compression", "", Kind::Compression},
};

const Field *field(View key) {
  for (const auto &item : fields) if (item.key == key) return &item;
  return nullptr;
}

bool valid(const Field &item, View value) {
  if (value.empty() || value.size() > 65536) return false;
  if (item.kind == Kind::Text)
    return std::none_of(value.begin(), value.end(), [](unsigned char c) { return c < 32 || c == 127; });
  if (item.kind == Kind::Choice) {
    auto choices = item.choices;
    while (!choices.empty()) {
      const auto space = choices.find(' ');
      if (choices.substr(0, space) == value) return true;
      if (space == View::npos) break;
      choices.remove_prefix(space + 1);
    }
    return false;
  }
  if (item.kind == Kind::Resolution && (value == "auto" || value == "original")) return true;
  if (item.kind == Kind::Compression && value == "auto") return true;
  uint64_t number = 0;
  const auto last = value.data() + value.size();
  const auto result = std::from_chars(value.data(), last, number);
  if (result.ec != std::errc{} || result.ptr != last) return false;
  if (item.kind == Kind::Budget) return true;
  if (item.kind == Kind::Compression) return number <= 100;
  return number <= std::numeric_limits<int>::max() && (item.kind != Kind::Resolution || number > 0);
}

constexpr Field scoped[] = {
    {"O:history_count", "", Kind::Choice, "auto 1 5 10 25"},
    {"O:instance_mode", "", Kind::Choice, "follow frozen unlinked"},
    {"O:lighting", "", Kind::Choice, "hybrid blendity engine"},
    {"O:preview", "", Kind::Choice, "simplified last full"},
    {"O:stairs", "", Kind::Choice, "automatic ramp steps hybrid mesh"},
    {"O:collision", "", Kind::Choice, "adaptive continuous manual"},
    {"M:unsupported", "", Kind::Choice, "automatic ask editable"},
    {"T:import_mode", "", Kind::Choice, "automatic enforce export_only"},
    {"T:resolution", "", Kind::Resolution},
    {"T:compression", "", Kind::Compression},
    {"T:format", "", Kind::Choice, "auto png jpeg exr"},
};

const Field *setting(View address) {
  const auto key = address.substr(address.rfind(':') + 1);
  if (address.front() == 'P') return field(key);
  for (const auto &item : scoped)
    if (item.key.front() == address.front() && item.key.substr(2) == key) return &item;
  return nullptr;
}

bool legacy(View address) {
  const auto *item = setting(address);
  return item && (address.front() != 'P' || item->legacy);
}
constexpr View digits = "0123456789abcdef";
bool hex(View bytes, size_t limit) {
  return bytes.size() % 2 == 0 && bytes.size() / 2 <= limit && bytes.find_first_not_of(digits) == View::npos;
}

bool parse(View record, std::string &address, std::string &value) {
  if (record.size() < 4 || record[1] != ':' || record[0] < 'A' || record[0] > 'Z' ||
      record[0] == 'W' || record[0] == 'R') return false;
  const auto split = record.find(':', 2);
  if (split == View::npos || !hex(record.substr(2, split - 2), 4096)) return false;
  if ((record[0] == 'P' && split != 2) || (View("OMT").find(record[0]) != View::npos && split == 2)) return false;
  const auto colon = record.find(':', split + 1);
  if (colon == View::npos) return false;
  const auto key = record.substr(split + 1, colon - split - 1);
  if (key.empty() || std::any_of(key.begin(), key.end(), [](unsigned char c) { return c < 32 || c == 127; }))
    return false;
  address.assign(record.substr(0, colon));
  const auto encoded = record.substr(colon + 1);
  if (!hex(encoded, 65536)) return false;
  for (size_t i = 0; i < encoded.size(); i += 2)
    value.push_back(static_cast<char>(digits.find(encoded[i]) * 16 + digits.find(encoded[i + 1])));
  const auto *item = setting(address);
  return !item || valid(*item, value);
}

std::string address_of(View key) { return "P::" + std::string(key); }
}  // namespace

Store::Store() : bytes_(header.size() + end.size()) {}

bool Store::load(View bytes) {
  Store next;
  if (bytes.empty()) { *this = std::move(next); return true; }
  if (bytes.size() < header.size() + end.size() || bytes.size() > max_bytes ||
      bytes.substr(0, header.size()) != header || bytes.substr(bytes.size() - end.size()) != end) return false;
  next.bytes_ = bytes.size();
  bytes.remove_prefix(header.size());
  bytes.remove_suffix(end.size());
  while (!bytes.empty()) {
    if (bytes.front() != '|') return false;
    bytes.remove_prefix(1);
    const auto record = bytes.substr(0, bytes.find('|'));
    std::string address, value;
    if (!parse(record, address, value) || !next.records_.emplace(std::move(address), std::move(value)).second)
      return false;
    bytes.remove_prefix(record.size());
  }
  *this = std::move(next);
  return true;
}

std::string Store::serialize(bool legacy_only) const {
  std::string bytes(header);
  for (const auto &[address, value] : records_) {
    if (legacy_only && !legacy(address)) continue;
    bytes += '|' + address + ':';
    for (unsigned char c : value) {
      bytes += digits[c >> 4];
      bytes += digits[c & 15];
    }
  }
  bytes.append(end);
  return bytes;
}

std::string Store::save() const { return serialize(false); }
std::string Store::legacy_payload() const { return serialize(true); }

bool Store::replace_legacy(View bytes) {
  Store edited;
  if (bytes.empty() || !edited.load(bytes)) return false;
  for (const auto &entry : edited.records_) if (!legacy(entry.first)) return false;
  for (const auto &entry : records_) if (!legacy(entry.first)) edited.records_.insert(entry);
  edited.bytes_ = edited.save().size();
  if (edited.bytes_ > max_bytes) return false;
  bytes_ = edited.bytes_;
  records_.swap(edited.records_);
  return true;
}

std::string Store::get(View key) const {
  const auto *item = field(key);
  if (!item) return {};
  const auto it = records_.find(address_of(key));
  return it == records_.end() ? std::string(item->fallback) : it->second;
}

bool Store::has_override(View key) const {
  return field(key) && records_.count(address_of(key)) != 0;
}

bool Store::set(View key, View value) {
  const auto *item = field(key);
  if (!item || !valid(*item, value)) return false;
  const auto address = address_of(key);
  const auto existing = records_.find(address);
  const auto previous = existing == records_.end() ? 0 : address.size() + 2 + 2 * existing->second.size();
  const auto size = bytes_ - previous + address.size() + 2 + 2 * value.size();
  if (size > max_bytes) return false;
  records_[address].assign(value);
  bytes_ = size;
  return true;
}

bool Store::reset(View key) {
  if (!field(key)) return false;
  const auto it = records_.find(address_of(key));
  if (it == records_.end()) return true;
  bytes_ -= it->first.size() + 2 + 2 * it->second.size();
  records_.erase(it);
  return true;
}

bool Store::read(const std::string &dir) {
  std::string bytes;
  folder_.clear();
  if (!project_files::read_artist_settings(dir, bytes) || !load(bytes)) return false;
  folder_ = dir;
  original_ = std::move(bytes);
  return true;
}

bool Store::write(const std::string &dir) {
  if (dir.empty() || dir != folder_) return false;
  auto bytes = save();
  if (!project_files::save_artist_settings(dir, original_, bytes)) return false;
  original_.swap(bytes);
  return true;
}

}  // namespace bl::project_settings
