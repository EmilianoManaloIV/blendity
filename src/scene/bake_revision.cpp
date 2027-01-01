// SPDX-License-Identifier: GPL-2.0-or-later
#include "bake_revision.h"
#include "../core/hash.h"
#include "../core/math.h"
#include <set>

namespace bl::bake_revision {
namespace {
uint64_t add_word(uint64_t hash, uint64_t value) {
  uint8_t bytes[8];
  for (int i = 0; i < 8; ++i) bytes[i] = uint8_t(value >> (8 * i));
  return fnv1a(bytes, sizeof(bytes), hash);
}

float sample(const uint8_t *p) {
  uint32_t bits = 0;
  for (int i = 0; i < 4; ++i) bits |= uint32_t(p[i]) << (8 * i);
  float value;
  std::memcpy(&value, &bits, sizeof(value));
  return value;
}

bool valid_corners(const std::vector<uint8_t> &stream, const ll125::AtlasBinding &binding) {
  if (stream.empty() || stream.size() % 84) return false;
  for (size_t i = 0; i < stream.size(); i += 28) {
    const auto *p = stream.data() + i;
    if (!finite_bits(sample(p + 8)) || !finite_bits(sample(p + 12)) || !finite_bits(sample(p + 16)))
      return false;
    std::array<float, 2> placed;
    if (!ll125::atlas_uv(binding, {sample(p + 20), sample(p + 24)}, false, placed)) return false;
  }
  return true;
}

bool unique_ids(const std::vector<uint64_t> &ids, const Owners *exclude = nullptr) {
  std::set<uint64_t> seen;
  for (auto id : ids)
    if (!id || (exclude && exclude->count(id)) || !seen.insert(id).second) return false;
  return true;
}

bool complete(const Snapshot &s, const Owners &expected) {
  if (s.bindings.size() != expected.size() || s.corners.size() != expected.size() ||
      !unique_ids(s.clears, &expected) || !unique_ids(s.direct_lights)) return false;
  if (expected.empty()) return !s.clears.empty() && s.pages.empty() && s.direct_lights.empty();

  size_t remaining = 300000 * 28;
  std::set<uint64_t> referenced;
  for (const auto &[id, current] : expected) {
    const auto record = s.bindings.find(id), stream = s.corners.find(id);
    ll125::AtlasBinding binding;
    if (!id || record == s.bindings.end() || stream == s.corners.end() ||
        !ll125::decode_binding(record->second, binding) || !ll125::atlas_matches(binding, current) ||
        stream->second.size() > remaining || !valid_corners(stream->second, binding)) return false;
    remaining -= stream->second.size();
    referenced.insert(binding.page);
  }
  if (referenced.size() != s.pages.size()) return false;
  for (const auto &[id, bytes] : s.pages) {
    ll125::AtlasPage page;
    if (!referenced.count(id) || !ll125::decode_atlas(bytes, id, page) ||
        bool(page.flags & ll125::AtlasDirect) != !s.direct_lights.empty()) return false;
  }
  return true;
}
}  // namespace

std::string content_id(const Snapshot &s) {
  // Page IDs already hash the entire BAP1 payload. Verify those separately on receipt.
  uint64_t hash = kFnvBasis;
  auto fold = [&](const Records *records, bool payload) {
    hash = add_word(hash, records->size());
    for (const auto &[id, bytes] : *records) {
      hash = add_word(add_word(hash, id), bytes.size());
      if (payload) hash = fnv1a(bytes.data(), bytes.size(), hash);
    }
  };
  fold(&s.pages, false);
  fold(&s.bindings, true);
  fold(&s.corners, true);
  for (auto *ids : {&s.clears, &s.direct_lights}) {
    hash = add_word(hash, ids->size());
    for (auto id : *ids) hash = add_word(hash, id);
  }
  return std::to_string(hash);
}

RevisionResult apply(RevisionJournal &journal, const ChangeRecord &change,
                     const Snapshot &snapshot, const Owners &expected,
                     const RevisionJournal::Transaction &commit) {
  if (!commit || change.content_id != content_id(snapshot) || !complete(snapshot, expected))
    return RevisionResult::Invalid;
  return journal.apply(change, commit);
}
}  // namespace bl::bake_revision
