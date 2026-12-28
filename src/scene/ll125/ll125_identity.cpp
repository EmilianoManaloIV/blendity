// SPDX-License-Identifier: GPL-2.0-or-later
#include "ll125_identity.h"

#include <charconv>
#include <utility>

namespace bl::ll125 {
namespace {

bool token(std::string_view value)
{
  if (value.empty() || value.size() > 128) return false;
  for (char c : value) {
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
        (c >= '0' && c <= '9') || c == '_' || c == '-') continue;
    return false;
  }
  return true;
}

std::string checksum(std::string_view bytes)
{
  std::uint64_t sum = 14695981039346656037ULL;
  for (unsigned char byte : bytes) sum = (sum ^ byte) * 1099511628211ULL;
  return std::to_string(sum);
}

bool take(std::string_view &bytes, char delimiter, std::string &field)
{
  const auto end = bytes.find(delimiter);
  if (end > 128) return false;  // Includes npos.
  field.assign(bytes.data(), end);
  bytes.remove_prefix(end + 1);
  return true;
}

bool read_record(std::string_view &bytes, IdentityRecord &record)
{
  auto &u = record.update;
  std::string revision, deleted;
  if (!take(bytes, '|', u.key.source) || !take(bytes, '|', u.key.instance) ||
      !take(bytes, '|', u.key.submesh) || !take(bytes, '|', u.asset) ||
      !take(bytes, '|', revision) || !take(bytes, '|', deleted) ||
      !take(bytes, '\n', record.native_override)) return false;

  const char *end = revision.data() + revision.size();
  const auto parsed = std::from_chars(revision.data(), end, u.revision);
  if (parsed.ec != std::errc{} || parsed.ptr != end || revision.front() == '0') return false;
  if (deleted != "0" && deleted != "1") return false;
  u.tombstone = deleted == "1";
  return record.native_override.empty() || token(record.native_override);
}

}  // namespace

std::string identity_key(const IdentityKey &key)
{
  if (!token(key.scene) || !token(key.source) || !token(key.instance) ||
      !token(key.submesh)) return {};
  return "v1/" + key.scene + "/" + key.source + "/" + key.instance + "/" + key.submesh;
}

std::string asset_key(const std::string &scene, const std::string &asset)
{
  if (!token(scene) || !token(asset)) return {};
  return "v1/" + scene + "/asset/" + asset;
}

IdentityStore::IdentityStore(std::string scene, std::string owner)
    : scene_(std::move(scene)), owner_(std::move(owner))
{
}

IdentityResult IdentityStore::apply(const IdentityUpdate &u, bool restore)
{
  using Result = IdentityResult;
  const auto key = identity_key(u.key);
  if (key.empty() || u.key.scene != scene_ || !token(u.owner) || u.owner != owner_ ||
      !token(u.asset) || !u.revision) return Result::Rejected;

  // Remember even a first-seen deletion so delayed creation cannot resurrect it.
  auto [it, inserted] = records_.try_emplace(key);
  auto &current = it->second.update;
  if (!inserted) {
    if (u.revision < current.revision) return Result::Rejected;
    if (u.revision == current.revision) {
      return u.asset == current.asset && u.tombstone == current.tombstone ?
                 Result::Replay : Result::Rejected;
    }
    if (u.tombstone && u.asset != current.asset) return Result::Rejected;
    if (current.tombstone && !u.tombstone && !restore) return Result::Rejected;
  }
  current = u;
  return Result::Applied;
}

bool IdentityStore::set_override(const IdentityKey &key, const std::string &value)
{
  auto it = records_.find(identity_key(key));
  if (it == records_.end() || it->second.update.tombstone ||
      (!value.empty() && !token(value))) return false;
  it->second.native_override = value;
  return true;
}

const IdentityRecord *IdentityStore::find(const IdentityKey &key) const
{
  const auto it = records_.find(identity_key(key));
  return it == records_.end() ? nullptr : &it->second;
}

std::string IdentityStore::save() const
{
  if (!token(scene_) || !token(owner_)) return {};
  std::string body = "LLID1|" + scene_ + "|" + owner_ + "\n";
  for (const auto &entry : records_) {
    const auto &u = entry.second.update;
    body += u.key.source + "|" + u.key.instance + "|" + u.key.submesh + "|" + u.asset +
            "|" + std::to_string(u.revision) + (u.tombstone ? "|1|" : "|0|") +
            entry.second.native_override + "\n";
  }
  return checksum(body) + "\n" + body;
}

bool IdentityStore::load(std::string_view bytes)
{
  if (!records_.empty() || !token(scene_) || !token(owner_)) return false;
  std::string sum;
  if (!take(bytes, '\n', sum) || sum != checksum(bytes)) return false;
  const std::string header = "LLID1|" + scene_ + "|" + owner_ + "\n";
  if (bytes.substr(0, header.size()) != header) return false;
  bytes.remove_prefix(header.size());

  IdentityStore staged(scene_, owner_);
  while (!bytes.empty()) {
    IdentityRecord record;
    record.update.key.scene = scene_;
    record.update.owner = owner_;
    if (!read_record(bytes, record)) return false;
    const auto key = identity_key(record.update.key);
    if (staged.records_.count(key) || staged.apply(record.update) != IdentityResult::Applied)
      return false;
    staged.records_.at(key).native_override = std::move(record.native_override);
  }
  records_.swap(staged.records_);
  return true;
}

}  // namespace bl::ll125
