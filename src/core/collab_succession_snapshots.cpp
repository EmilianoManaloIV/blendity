// SPDX-License-Identifier: GPL-2.0-or-later
#include "collab_succession_channel.h"
#include "collab_succession_codec.h"
#include "collab_project.h"
#include "collab_wire.h"
#include <algorithm>

namespace bl::collab {
namespace {
using namespace succession_wire;
bool fail(std::string &error, const char *text) { error = text; return false; }
bool valid_manifest(const TrustedManifest &m) {
  if (!valid_digest(m.head) || m.administration.size() > (1u << 20) || m.nominees.size() > 64) return false;
  std::set<std::string> seen;
  for (const auto &id : m.nominees)
    if (id.empty() || id.size() > 128 || !seen.insert(id).second) return false;
  return true;
}
// Full validation precedes publication of the immutable archive object. A
// failed destination import may leave unreachable immutable objects, never HEAD.
bool unpack(const std::string &bytes, const std::string &project, const std::string &root,
            TrustedManifest &out, Store *destination, std::string &error) {
  if (bytes.size() > bundle_limit || bytes.compare(0, 4, "BTS1")) return fail(error, "Invalid trusted bundle");
  Reader reader{bytes, 4};
  TrustedManifest m;
  std::string ranks;
  if (!reader.take(m.head, 64) || !reader.take(m.administration, 1u << 20) ||
      !reader.take(ranks, 64 * 132)) return fail(error, "Malformed trusted manifest");
  Reader names{ranks};
  while (!names.done()) {
    std::string id;
    if (m.nominees.size() == 64 || !names.take(id, 128)) return fail(error, "Malformed nominee list");
    m.nominees.push_back(std::move(id));
  }
  if (!valid_manifest(m)) return fail(error, "Invalid trusted manifest");
  std::set<std::string> seen, tips;
  while (!reader.done()) {
    Revision r;
    std::string encoded;
    if (seen.size() >= history_limit || !reader.take(encoded, bundle_limit) || !decode_revision(encoded, r) ||
        record_value(r.records, "project/id") != Value(project) || revision_id(r.parents, r.records) != r.id ||
        seen.count(r.id) || (r.parents.empty() != (r.id == root))) return fail(error, "Invalid trusted revision");
    for (const auto &parent : r.parents) {
      if (!seen.count(parent)) return fail(error, "Missing trusted revision parent");
      tips.erase(parent);
    }
    if (destination && !destination->import_revision(r, error)) return false;
    seen.insert(r.id);
    tips.insert(r.id);
  }
  if (tips.size() != 1 || !tips.count(m.head) || !seen.count(root)) return fail(error, "Incomplete project history");
  out = std::move(m);
  return true;
}
}

SuccessionSnapshots::SuccessionSnapshots(std::filesystem::path directory, std::string project, std::string root)
    : archive_(std::move(directory)), project_(std::move(project)), root_(std::move(root)) {}

bool SuccessionSnapshots::open(std::string &error) {
  verified_.clear();
  if (!collaboration_id(project_) || !valid_digest(root_)) return fail(error, "Invalid project or root identity");
  return archive_.open(error);
}

bool SuccessionSnapshots::stage(const Store &source, const TrustedManifest &m, std::string &digest, std::string &error) {
  using namespace succession_wire;
  if (!valid_manifest(m)) return fail(error, "Invalid trusted manifest");
  std::string bytes = "BTS1", ranks;
  for (const auto &id : m.nominees) field(ranks, id, 64 * 132);
  field(bytes, m.head, bundle_limit);
  field(bytes, m.administration, bundle_limit);
  field(bytes, ranks, bundle_limit);
  // Postorder both merge parents without recursion or retaining ancestors' record data.
  std::vector<std::pair<std::string, bool>> pending{{m.head, false}};
  std::set<std::string> visited;
  while (!pending.empty()) {
    auto [id, write] = pending.back();
    pending.pop_back();
    if (!write) {
      if (!visited.insert(id).second) continue;
      std::vector<std::string> parents;
      if (visited.size() > history_limit || !source.read_parents(id, parents, error, project_))
        return fail(error, "Missing or excessive project history");
      pending.emplace_back(id, true);
      for (auto it = parents.rbegin(); it != parents.rend(); ++it) pending.emplace_back(*it, false);
      continue;
    }
    Revision r;
    std::string encoded;
    if (!source.read_revision(id, r, error) || !encode_revision(r, encoded) || !field(bytes, encoded, bundle_limit))
      return fail(error, "Unreadable or oversized trusted history");
  }
  auto next = revision_id({}, {{"bundle", bytes}});
  if (!install(next, bytes, error)) return false;
  digest = std::move(next);
  return true;
}

bool SuccessionSnapshots::install(const std::string &digest, const std::string &bytes, std::string &error) {
  TrustedManifest m;
  if (!valid_digest(digest) || !unpack(bytes, project_, root_, m, nullptr, error)) return false;
  Revision archive{digest, {}, {{"bundle", bytes}}};
  if (!archive_.import_revision(archive, error)) return false;
  if (verified_.size() >= 128) verified_.clear();
  verified_[digest] = std::move(m);
  return true;
}

bool SuccessionSnapshots::bundle(const std::string &digest, std::string &bytes, std::string &error) const {
  Revision archive;
  if (!archive_.read_revision(digest, archive, error)) return false;
  auto found = archive.records.find("bundle");
  if (!archive.parents.empty() || archive.records.size() != 1 || found == archive.records.end() ||
      found->second.size() > succession_wire::bundle_limit) return fail(error, "Invalid private archive object");
  bytes = std::move(found->second);
  return true;
}

bool SuccessionSnapshots::read(const std::string &digest, TrustedManifest &m, std::string &error) const {
  auto cached = verified_.find(digest);
  if (cached != verified_.end()) { m = cached->second; return true; }
  std::string bytes;
  if (!bundle(digest, bytes, error) || !unpack(bytes, project_, root_, m, nullptr, error)) return false;
  if (verified_.size() >= 128) verified_.clear();
  verified_[digest] = m;
  return true;
}

bool SuccessionSnapshots::restore(const std::string &digest, Store &destination, TrustedManifest &m,
                                  std::string &error) const {
  std::string bytes;
  return bundle(digest, bytes, error) && unpack(bytes, project_, root_, m, &destination, error);
}
} // namespace bl::collab
