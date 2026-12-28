// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_assets_catalog.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <tuple>
#include <utility>

namespace bl::artist126::assets {
namespace {
constexpr size_t maxAssets = 16384;
constexpr size_t maxUsers = 4096;
constexpr size_t maxBytes = 16 * 1024 * 1024;

bool token(std::string_view value) {
  return !value.empty() && value.size() <= 128 && std::all_of(value.begin(), value.end(), [](char ch) {
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_' || ch == '-';
  });
}

bool label(std::string_view value) {
  return !value.empty() && value.size() <= 256 && std::all_of(value.begin(), value.end(), [](char ch) {
    return ch >= '!' && ch <= '~';
  });
}

bool valid_user(const User &user) { return token(user.scene) && token(user.object); }

bool reserved_part(std::string_view part) {
  if (part == ".git" || part == ".blendity-recovery") return true;
  auto stem = part.substr(0, part.find('.'));
  while (!stem.empty() && stem.back() == ' ') stem.remove_suffix(1);
  if (stem == "con" || stem == "prn" || stem == "aux" || stem == "nul" ||
      stem == "conin$" || stem == "conout$") return true;
  return stem.size() == 4 && (stem.substr(0, 3) == "com" || stem.substr(0, 3) == "lpt") &&
         stem.back() >= '0' && stem.back() <= '9';
}

bool indexed_path(const Asset &asset, std::string &key) {
  if (!path_key(asset.path, key)) return false;
  key.insert(0, asset.recoveredAt ? "R/" : "A/");
  return true;
}

bool same_metadata(const Asset &a, const Asset &b) {
  return std::tie(a.id, a.origin, a.engineId, a.path, a.fingerprint, a.revision, a.kind, a.originalPath, a.recoveredAt) ==
         std::tie(b.id, b.origin, b.engineId, b.path, b.fingerprint, b.revision, b.kind, b.originalPath, b.recoveredAt);
}

bool same_asset(const Asset &a, const Asset &b) { return same_metadata(a, b) && a.users == b.users; }

// Detect accidental changes to syntactically valid records, such as a changed revision.
uint64_t snapshot_checksum(std::string_view bytes) {
  uint64_t checksum = 14695981039346656037ull;
  for (unsigned char byte : bytes) {
    checksum ^= byte;
    checksum *= 1099511628211ull;
  }
  return checksum;
}

bool read_uint(std::string_view field, uint64_t &value) {
  if (field.empty() || (field.size() > 1 && field.front() == '0')) return false;
  const auto end = field.data() + field.size();
  const auto result = std::from_chars(field.data(), end, value);
  return result.ec == std::errc{} && result.ptr == end;
}

template<size_t N> bool read_fields(std::string_view &bytes, std::array<std::string_view, N> &fields) {
  const size_t end = bytes.find('\n');
  if (end > 4096) return false;
  auto line = bytes.substr(0, end);
  bytes.remove_prefix(end + 1);
  for (size_t i = 0; i + 1 < N; ++i) {
    const size_t separator = line.find('\t');
    if (separator == line.npos) return false;
    fields[i] = line.substr(0, separator);
    line.remove_prefix(separator + 1);
  }
  fields.back() = line;
  return line.find('\t') == line.npos;
}

bool read_asset(std::string_view &bytes, Asset &asset) {
  std::array<std::string_view, 11> row;
  uint64_t kind = 0, userCount = 0;
  if (!read_fields(bytes, row) || row[0] != "A" || !read_uint(row[6], asset.revision) ||
      !read_uint(row[7], kind) || kind > static_cast<unsigned>(Kind::Other) ||
      !read_uint(row[9], asset.recoveredAt) || !read_uint(row[10], userCount) || userCount > maxUsers) return false;
  asset.id = row[1];
  asset.origin = row[2];
  asset.engineId = row[3];
  asset.path = row[4];
  asset.fingerprint = row[5];
  asset.kind = static_cast<Kind>(kind);
  asset.originalPath = row[8];
  for (uint64_t i = 0; i < userCount; ++i) {
    std::array<std::string_view, 3> user;
    if (!read_fields(bytes, user) || user[0] != "U" || !token(user[1]) || !token(user[2]) ||
        !asset.users.insert(User{std::string(user[1]), std::string(user[2])}).second) return false;
  }
  return true;
}
}  // namespace

bool path_key(std::string_view path, std::string &key) {
  if (path.empty() || path.size() > 1024) return false;
  std::string candidate;
  candidate.reserve(path.size());
  for (char ch : path) {
    if (ch < ' ' || ch > '~' || std::string_view("\\:<>\"|?*~").find(ch) != std::string_view::npos) return false;
    candidate += ch >= 'A' && ch <= 'Z' ? char(ch - 'A' + 'a') : ch;
  }
  std::string_view remaining(candidate);
  for (;;) {
    const size_t separator = remaining.find('/');
    const auto part = remaining.substr(0, separator);
    if (part.empty() || part.size() > 255 || part.back() == '.' || part.back() == ' ' || reserved_part(part)) return false;
    if (separator == remaining.npos) break;
    remaining.remove_prefix(separator + 1);
  }
  key = std::move(candidate);
  return true;
}

bool User::operator<(const User &other) const { return std::tie(scene, object) < std::tie(other.scene, other.object); }
bool User::operator==(const User &other) const { return scene == other.scene && object == other.object; }

Catalog::Catalog(std::string project, std::string destination, std::string branch)
    : project_(std::move(project)), destination_(std::move(destination)), branch_(std::move(branch)) {}

bool Catalog::valid_scope() const { return token(project_) && token(destination_) && token(branch_); }

const Asset *Catalog::find(std::string_view id) const {
  const auto it = entries_.find(id);
  return it == entries_.end() ? nullptr : &it->second;
}

bool Catalog::path_available(const std::string &key, std::string_view sameId) const {
  const auto exact = paths_.find(key);
  if (exact != paths_.end() && exact->second != sameId) return false;
  // A file cannot also be a directory in either native root.
  for (size_t end = key.find('/', 2); end != key.npos; end = key.find('/', end + 1)) {
    const auto ancestor = paths_.find(std::string_view(key).substr(0, end));
    if (ancestor != paths_.end() && ancestor->second != sameId) return false;
  }
  const std::string prefix = key + '/';
  auto child = paths_.lower_bound(prefix);
  if (child != paths_.end() && child->second == sameId) ++child;
  return child == paths_.end() || child->first.compare(0, prefix.size(), prefix) != 0;
}

bool Catalog::insert(Asset asset) {
  std::string key, originalKey;
  if (entries_.size() >= maxAssets || !token(asset.id) || !token(asset.origin) || !label(asset.engineId) ||
      !label(asset.fingerprint) || !asset.revision || static_cast<unsigned>(asset.kind) > static_cast<unsigned>(Kind::Other) ||
      asset.users.size() > maxUsers || !std::all_of(asset.users.begin(), asset.users.end(), valid_user) ||
      !indexed_path(asset, key) || !path_available(key, {}) || find(asset.id) || engineIds_.count(asset.engineId)) return false;
  if (asset.recoveredAt ? !path_key(asset.originalPath, originalKey) : !asset.originalPath.empty()) return false;
  const std::string id = asset.id;
  const auto item = entries_.emplace(id, std::move(asset)).first;
  auto engine = engineIds_.end();
  try {
    engine = engineIds_.emplace(item->second.engineId, id).first;
    paths_.emplace(std::move(key), id);
  } catch (...) {
    if (engine != engineIds_.end()) engineIds_.erase(engine);
    entries_.erase(item);
    throw;
  }
  fresh_ = false;
  return true;
}

bool Catalog::replace(Entries::iterator old, Asset asset) {
  std::string oldKey, nextKey;
  if (!indexed_path(old->second, oldKey) || !indexed_path(asset, nextKey) || !path_available(nextKey, asset.id)) return false;
  if (nextKey != oldKey) {
    paths_.emplace(std::move(nextKey), asset.id);
    paths_.erase(oldKey);
  }
  old->second = std::move(asset);
  return true;
}

bool Catalog::put(Asset asset) {
  if (!valid_scope() || asset.recoveredAt || !asset.originalPath.empty()) return false;
  const auto it = entries_.find(asset.id);
  if (it == entries_.end()) return insert(std::move(asset));
  const Asset &old = it->second;
  if (old.recoveredAt || old.origin != asset.origin || old.engineId != asset.engineId || old.kind != asset.kind ||
      asset.revision < old.revision || !label(asset.fingerprint)) return false;
  if (asset.revision == old.revision) return same_metadata(old, asset);
  asset.users = old.users;
  return replace(it, std::move(asset));
}

bool Catalog::add(std::string_view id, const User &user) {
  const auto it = entries_.find(id);
  if (it == entries_.end() || !valid_user(user)) return false;
  auto &users = it->second.users;
  if (users.count(user)) return true;
  if (users.size() >= maxUsers) return false;
  users.insert(user);
  return true;
}

bool Catalog::release(std::string_view id, const User &user) {
  const auto it = entries_.find(id);
  return it != entries_.end() && it->second.users.erase(user) != 0;
}

bool Catalog::relocate(const Asset &expected, std::string path, uint64_t recoveredAt) {
  const auto it = entries_.find(expected.id);
  if (it == entries_.end() || !same_asset(it->second, expected)) return false;
  Asset next = it->second;
  if (next.recoveredAt) {
    if (recoveredAt || path != next.originalPath) return false;
    next.originalPath.clear();
  } else if (recoveredAt) {
    if (!next.users.empty()) return false;
    next.originalPath = next.path;
  }
  next.path = std::move(path);
  next.recoveredAt = recoveredAt;
  return replace(it, std::move(next));
}

bool Catalog::erase_recovered(const Asset &expected) {
  const auto it = entries_.find(expected.id);
  if (it == entries_.end() || !it->second.recoveredAt || !it->second.users.empty() || !same_asset(it->second, expected)) return false;
  std::string key;
  if (!indexed_path(it->second, key)) return false;
  paths_.erase(key);
  engineIds_.erase(it->second.engineId);
  entries_.erase(it);
  return true;
}

bool Catalog::save(std::string &bytes) const {
  if (!valid_scope()) return false;
  std::string snapshot = "BLASSET\t1\t" + project_ + '\t' + destination_ + '\t' + branch_ + '\t' +
                         std::to_string(entries_.size()) + '\n';
  for (const auto &item : entries_) {
    const auto &a = item.second;
    snapshot += "A\t" + a.id + '\t' + a.origin + '\t' + a.engineId + '\t' + a.path + '\t' + a.fingerprint + '\t' +
                std::to_string(a.revision) + '\t' + std::to_string(static_cast<unsigned>(a.kind)) + '\t' +
                a.originalPath + '\t' + std::to_string(a.recoveredAt) + '\t' + std::to_string(a.users.size()) + '\n';
    if (snapshot.size() > maxBytes) return false;
    for (const auto &user : a.users) {
      snapshot += "U\t" + user.scene + '\t' + user.object + '\n';
      if (snapshot.size() > maxBytes) return false;
    }
  }
  snapshot += "C\t" + std::to_string(snapshot_checksum(snapshot)) + '\n';
  if (snapshot.size() > maxBytes) return false;
  bytes = std::move(snapshot);
  return true;
}

bool Catalog::load(std::string_view bytes) {
  if (!fresh_ || !valid_scope() || bytes.size() > maxBytes) return false;
  const auto snapshot = bytes;
  std::array<std::string_view, 6> header;
  uint64_t count = 0;
  if (!read_fields(bytes, header) || header[0] != "BLASSET" || header[1] != "1" ||
      header[2] != project_ || header[3] != destination_ || header[4] != branch_ ||
      !read_uint(header[5], count) || count > maxAssets) return false;
  Catalog staged(project_, destination_, branch_);
  for (uint64_t i = 0; i < count; ++i) {
    Asset asset;
    if (!read_asset(bytes, asset) || !staged.insert(std::move(asset))) return false;
  }
  const auto records = snapshot.substr(0, snapshot.size() - bytes.size());
  std::array<std::string_view, 2> footer;
  uint64_t checksum = 0;
  if (!read_fields(bytes, footer) || footer[0] != "C" || !read_uint(footer[1], checksum) || !bytes.empty() ||
      checksum != snapshot_checksum(records)) return false;
  entries_.swap(staged.entries_);
  engineIds_.swap(staged.engineIds_);
  paths_.swap(staged.paths_);
  fresh_ = false;
  return true;
}

}  // namespace bl::artist126::assets
