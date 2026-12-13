// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "collab_store.h"

#include <cstddef>
#include <string>
#include <vector>

namespace bl::collab {

enum class MessageKind : unsigned char {
  Hello = 1, Tip, Want, Revision, Lock, Granted, Release, Propose, Refused, Renew, Goodbye, Commit,
  WantParents, Parents, ScopedPropose
};

struct Message {
  MessageKind kind = MessageKind::Hello;
  std::vector<std::string> fields;
};

constexpr size_t max_wire_bytes = 64 * 1024 * 1024;
bool encode_message(const Message &message, std::string &out);
bool decode_message(const std::string &bytes, Message &out);
bool encode_revision(const Revision &revision, std::string &out);
bool decode_revision(const std::string &bytes, Revision &out);
bool revision_fits(size_t parent_count, const RecordMap &records);
bool valid_digest(const std::string &id);

}  // namespace bl::collab
