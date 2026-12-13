// SPDX-License-Identifier: GPL-2.0-or-later
#include "collab_session.h"

#include <algorithm>
#include <set>

namespace bl::collab {
namespace {

constexpr uint32_t max_changes = 4096;
constexpr size_t max_key_bytes = 384;
const std::string magic = "BLENDITY_EDIT1";

bool contains(const std::string &parent, const std::string &key) {
  return parent.empty() || parent == key ||
         (key.size() > parent.size() && key.compare(0, parent.size(), parent) == 0 && key[parent.size()] == '/');
}

bool overlaps(const std::string &a, const std::string &b) {
  return contains(a, b) || contains(b, a);
}

bool valid_edit(const Edit &edit) {
  if (edit.changes.empty() || edit.changes.size() > max_changes) return false;
  std::set<std::string> keys;
  for (const Change &change : edit.changes) {
    if (!valid_record_key(change.key) || !keys.insert(change.key).second || change.before == change.after) return false;
  }
  return true;
}

void put_u32(std::string &out, uint32_t value) {
  for (int shift : {24, 16, 8, 0}) out.push_back(static_cast<char>((value >> shift) & 255));
}

bool put_string(std::string &out, const std::optional<std::string> &value) {
  if (out.size() > max_edit_bytes - 4 || (value && value->size() > max_edit_bytes - 4 - out.size())) return false;
  put_u32(out, value ? static_cast<uint32_t>(value->size()) : UINT32_MAX);
  if (value) out += *value;
  return true;
}

class EditReader {
public:
  explicit EditReader(const std::string &bytes) : bytes_(bytes) {}

  bool u32(uint32_t &value) {
    if (bytes_.size() - pos_ < 4) return false;
    value = 0;
    for (int i = 0; i < 4; ++i) value = (value << 8) | static_cast<unsigned char>(bytes_[pos_++]);
    return true;
  }

  bool string(std::optional<std::string> &value) {
    uint32_t length = 0;
    if (!u32(length)) return false;
    if (length == UINT32_MAX) {
      value.reset();
      return true;
    }
    if (length > bytes_.size() - pos_) return false;
    value = bytes_.substr(pos_, length);
    pos_ += length;
    return true;
  }

  bool done() const { return pos_ == bytes_.size(); }

private:
  const std::string &bytes_;
  size_t pos_ = magic.size();
};

}  // namespace

bool valid_record_key(const std::string &key) {
  if (key.empty() || key.size() > max_key_bytes || key.front() == '/' || key.back() == '/') return false;
  size_t begin = 0;
  for (size_t i = 0; i <= key.size(); ++i) {
    if (i == key.size() || key[i] == '/') {
      const size_t length = i - begin;
      if (length == 0 || (length <= 2 && key.compare(begin, length, "..", length) == 0)) return false;
      begin = i + 1;
      continue;
    }
    const unsigned char ch = key[i];
    if (!(ch >= 'a' && ch <= 'z') && !(ch >= 'A' && ch <= 'Z') &&
        !(ch >= '0' && ch <= '9') && ch != '_' && ch != '-' && ch != '.') return false;
  }
  return true;
}

void LeaseAuthority::expire(Clock::time_point now) {
  for (auto it = leases_.begin(); it != leases_.end();) {
    if (it->second.expires <= now) it = leases_.erase(it);
    else ++it;
  }
}

std::optional<Lease> LeaseAuthority::acquire(const std::string &peer, std::vector<std::string> resources,
                                             Clock::time_point now) {
  expire(now);
  if (peer.empty() || peer.size() > 128 || resources.empty() || resources.size() > 128 ||
      leases_.size() >= 128 || next_token_ == 0) return {};
  for (const std::string &key : resources)
    if (!key.empty() && !valid_record_key(key)) return {};
  std::sort(resources.begin(), resources.end());
  resources.erase(std::unique(resources.begin(), resources.end()), resources.end());
  for (const auto &entry : leases_) {
    if (entry.second.lease.peer == peer) continue;
    for (const std::string &held : entry.second.lease.resources)
      for (const std::string &requested : resources)
        if (overlaps(held, requested)) return {};
  }
  Lease lease{next_token_++, peer, std::move(resources)};
  leases_.emplace(lease.token, Entry{lease, now + lifetime});
  return lease;
}

bool LeaseAuthority::renew(const std::string &peer, uint64_t token, Clock::time_point now) {
  expire(now);
  auto it = leases_.find(token);
  if (it == leases_.end() || it->second.lease.peer != peer) return false;
  it->second.expires = now + lifetime;
  return true;
}

void LeaseAuthority::release(const std::string &peer, uint64_t token) {
  auto it = leases_.find(token);
  if (it != leases_.end() && it->second.lease.peer == peer) leases_.erase(it);
}

void LeaseAuthority::disconnect(const std::string &peer) {
  for (auto it = leases_.begin(); it != leases_.end();) {
    if (it->second.lease.peer == peer) it = leases_.erase(it);
    else ++it;
  }
}

bool LeaseAuthority::covers(const std::string &peer, uint64_t token, const Edit &edit, Clock::time_point now) {
  expire(now);
  auto it = leases_.find(token);
  if (it == leases_.end() || it->second.lease.peer != peer || !valid_edit(edit)) return false;
  const auto &resources = it->second.lease.resources;
  return std::all_of(edit.changes.begin(), edit.changes.end(), [&](const Change &change) {
    return std::any_of(resources.begin(), resources.end(), [&](const std::string &key) { return contains(key, change.key); });
  });
}

std::vector<Lease> LeaseAuthority::active(Clock::time_point now) {
  expire(now);
  std::vector<Lease> result;
  for (const auto &entry : leases_) result.push_back(entry.second.lease);
  return result;
}

std::optional<std::string> Replica::value(const std::string &key) const {
  auto it = records_.find(key);
  if (it == records_.end()) return {};
  return it->second;
}

std::optional<OrderedEdit> Replica::propose(const std::string &author, uint64_t token, const Edit &edit,
                                          LeaseAuthority::Clock::time_point now, const PersistEdit &persist) {
  if (sequence_ == UINT64_MAX || !authority_.covers(author, token, edit, now)) return {};
  OrderedEdit ordered{sequence_ + 1, author, edit};
  if (!receive(ordered, persist)) return {};
  return ordered;
}

bool Replica::receive(const OrderedEdit &ordered, const PersistEdit &persist) {
  if (sequence_ == UINT64_MAX || ordered.sequence != sequence_ + 1 || ordered.author.empty() ||
      ordered.author.size() > 128 || !persist ||
      !matches_before(ordered.edit, [this](const std::string &key) { return value(key); })) return false;
  if (!persist(ordered)) return false;
  for (const Change &change : ordered.edit.changes) {
    if (change.after) records_[change.key] = *change.after;
    else records_.erase(change.key);
  }
  sequence_ = ordered.sequence;
  return true;
}

bool matches_before(const Edit &edit, const LookupRecord &lookup) {
  if (!valid_edit(edit)) return false;
  return std::all_of(edit.changes.begin(), edit.changes.end(), [&](const Change &change) {
    return lookup(change.key) == change.before;
  });
}

Edit inverse_edit(const Edit &edit) {
  Edit result;
  result.changes.reserve(edit.changes.size());
  for (const Change &change : edit.changes) result.changes.push_back({change.key, change.after, change.before});
  return result;
}

bool encode_edit(const Edit &edit, std::string &bytes) {
  if (!valid_edit(edit)) return false;
  std::string encoded = magic;
  put_u32(encoded, static_cast<uint32_t>(edit.changes.size()));
  for (const Change &change : edit.changes) {
    if (!put_string(encoded, change.key) || !put_string(encoded, change.before) || !put_string(encoded, change.after)) return false;
  }
  bytes = std::move(encoded);
  return true;
}

bool decode_edit(const std::string &bytes, Edit &edit) {
  if (bytes.size() > max_edit_bytes || bytes.compare(0, magic.size(), magic) != 0) return false;
  EditReader reader(bytes);
  uint32_t count = 0;
  if (!reader.u32(count) || count == 0 || count > max_changes) return false;
  Edit decoded;
  decoded.changes.reserve(count);
  for (uint32_t i = 0; i < count; ++i) {
    Change change;
    std::optional<std::string> key;
    if (!reader.string(key) || !key || !reader.string(change.before) || !reader.string(change.after)) return false;
    change.key = std::move(*key);
    decoded.changes.push_back(std::move(change));
  }
  if (!reader.done() || !valid_edit(decoded)) return false;
  edit = std::move(decoded);
  return true;
}

}  // namespace bl::collab
