// SPDX-License-Identifier: GPL-2.0-or-later
#include "collab_wire.h"
#include "collab_session.h"

#include <array>
#include <cstdint>

namespace bl::collab {
namespace {

constexpr std::array<unsigned char, 15> field_counts{{2, 1, 1, 1, 1, 2, 1, 2, 1, 1, 0, 3, 1, 2, 3}};
constexpr uint32_t max_records = 65536;
constexpr size_t revision_envelope = 9;
constexpr const char *message_magic = "BCP2";
constexpr const char *revision_magic = "BCR1";

void put_int(std::string &out, uint32_t size) {
  for (int shift : {24, 16, 8, 0}) out.push_back(static_cast<char>((size >> shift) & 255));
}

bool put_field(std::string &out, const std::string &field) {
  if (out.size() > max_wire_bytes - 4 || field.size() > max_wire_bytes - out.size() - 4) return false;
  put_int(out, static_cast<uint32_t>(field.size()));
  out += field;
  return true;
}

class Reader {
public:
  explicit Reader(const std::string &bytes) : bytes_(bytes) {}

  bool byte(unsigned char &out) {
    if (pos_ == bytes_.size()) return false;
    out = static_cast<unsigned char>(bytes_[pos_++]);
    return true;
  }

  bool integer(uint32_t &out) {
    if (bytes_.size() - pos_ < 4) return false;
    out = 0;
    for (int n = 0; n < 4; ++n) out = (out << 8) | static_cast<unsigned char>(bytes_[pos_++]);
    return true;
  }

  bool field(std::string &out, size_t limit = max_wire_bytes) {
    uint32_t count = 0;
    if (!integer(count) || count > limit || count > bytes_.size() - pos_) return false;
    out.assign(bytes_, pos_, count);
    pos_ += count;
    return true;
  }

  bool done() const { return pos_ == bytes_.size(); }

private:
  const std::string &bytes_;
  size_t pos_ = 4;
};

size_t field_limit(MessageKind kind, unsigned index) {
  if (kind == MessageKind::Revision) return max_wire_bytes - revision_envelope;
  if ((kind == MessageKind::Propose && index == 1) ||
      ((kind == MessageKind::Commit || kind == MessageKind::ScopedPropose) && index == 2))
    return max_edit_bytes;
  if (kind == MessageKind::Lock || (kind == MessageKind::Granted && index == 1)) return 128 * 385;
  return 128;
}

bool message_kind(unsigned int kind) { return kind >= 1 && kind <= field_counts.size(); }

}  // namespace

bool valid_digest(const std::string &id) {
  if (id.size() != 64) return false;
  for (unsigned char c : id)
    if (!(c >= '0' && c <= '9') && !(c >= 'a' && c <= 'f')) return false;
  return true;
}

bool encode_message(const Message &message, std::string &out) {
  const unsigned char kind = static_cast<unsigned char>(message.kind);
  if (!message_kind(kind) || field_counts[kind - 1] != message.fields.size()) return false;
  std::string bytes = message_magic;
  bytes.push_back(static_cast<char>(kind));
  for (unsigned i = 0; i < message.fields.size(); ++i)
    if (message.fields[i].size() > field_limit(message.kind, i) || !put_field(bytes, message.fields[i])) return false;
  out = std::move(bytes);
  return true;
}

bool decode_message(const std::string &bytes, Message &out) {
  if (bytes.size() < 5 || bytes.size() > max_wire_bytes || bytes.compare(0, 4, message_magic) != 0) return false;
  Reader reader(bytes);
  unsigned char kind = 0;
  if (!reader.byte(kind) || !message_kind(kind)) return false;
  Message message;
  message.kind = static_cast<MessageKind>(kind);
  message.fields.resize(field_counts[kind - 1]);
  for (unsigned i = 0; i < message.fields.size(); ++i)
    if (!reader.field(message.fields[i], field_limit(message.kind, i))) return false;
  if (!reader.done()) return false;
  out = std::move(message);
  return true;
}

bool revision_fits(size_t parent_count, const RecordMap &records) {
  if (parent_count > 2 || records.size() > max_records) return false;
  // Outer message, revision magic, ID, both counts, then length-prefixed fields.
  size_t remaining = max_wire_bytes - revision_envelope - 4 - (4 + 64) - 8 - parent_count * (4 + 64);
  for (const auto &entry : records) {
    if (!valid_record_key(entry.first) || 8 + entry.first.size() > remaining) return false;
    remaining -= 8 + entry.first.size();
    if (entry.second.size() > remaining) return false;
    remaining -= entry.second.size();
  }
  return true;
}

bool encode_revision(const Revision &revision, std::string &out) {
  if (!valid_digest(revision.id) || !revision_fits(revision.parents.size(), revision.records)) return false;
  std::string bytes = revision_magic;
  put_field(bytes, revision.id);
  put_int(bytes, static_cast<uint32_t>(revision.parents.size()));
  for (const std::string &parent : revision.parents)
    if (!valid_digest(parent) || parent == revision.id || !put_field(bytes, parent)) return false;
  put_int(bytes, static_cast<uint32_t>(revision.records.size()));
  for (const auto &entry : revision.records)
    if (!valid_record_key(entry.first) || !put_field(bytes, entry.first) || !put_field(bytes, entry.second)) return false;
  out = std::move(bytes);
  return true;
}

bool decode_revision(const std::string &bytes, Revision &out) {
  if (bytes.size() < 16 || bytes.size() > max_wire_bytes || bytes.compare(0, 4, revision_magic) != 0) return false;
  Reader reader(bytes);
  Revision revision;
  uint32_t count = 0;
  if (!reader.field(revision.id, 64) || !valid_digest(revision.id) || !reader.integer(count) || count > 2) return false;
  revision.parents.resize(count);
  for (std::string &parent : revision.parents)
    if (!reader.field(parent, 64) || !valid_digest(parent) || parent == revision.id) return false;
  if (!reader.integer(count) || count > max_records) return false;
  for (uint32_t i = 0; i < count; ++i) {
    std::string key, value;
    if (!reader.field(key, 384) || !valid_record_key(key) || !reader.field(value) ||
        !revision.records.emplace(std::move(key), std::move(value)).second) return false;
  }
  if (!reader.done()) return false;
  out = std::move(revision);
  return true;
}

}  // namespace bl::collab
