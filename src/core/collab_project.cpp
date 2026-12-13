// SPDX-License-Identifier: GPL-2.0-or-later
#include "collab_project.h"
#include "collab_wire.h"

#include <algorithm>
#include <random>
#include <set>

namespace bl::collab {
namespace {

constexpr char project_key[] = "project/id";

bool fail(std::string &error, const char *reason) {
  error = reason;
  return false;
}

RecordMap scene_subset(const RecordMap &records, const std::string &prefix) {
  RecordMap scene;
  for (auto it = records.lower_bound(prefix); it != records.end() && it->first.compare(0, prefix.size(), prefix) == 0; ++it)
    scene.emplace(*it);
  return scene;
}

bool structure_changed(const RecordMap &base, const RecordMap &side, const std::string &prefix) {
  return base.empty() != side.empty() ||
         record_value(base, prefix + "scene/layout") != record_value(side, prefix + "scene/layout") ||
         record_value(base, prefix + "scene/opaque") != record_value(side, prefix + "scene/opaque");
}

bool structural_conflicts(const Revision &base, const Revision &local, const Revision &remote,
                          MergeResult &preview, std::string &error) {
  std::set<std::string> prefixes;
  for (const RecordMap *side : {&base.records, &local.records, &remote.records}) {
    for (auto it = side->lower_bound("scenes/"); it != side->end() && it->first.compare(0, 7, "scenes/") == 0; ++it) {
      const auto end = it->first.find('/', 7);
      if (end != std::string::npos) prefixes.insert(it->first.substr(0, end + 1));
    }
  }
  for (const auto &prefix : prefixes) {
    const auto ancestor = scene_subset(base.records, prefix);
    const auto left = scene_subset(local.records, prefix);
    const auto right = scene_subset(remote.records, prefix);
    if (left == right || left == ancestor || right == ancestor ||
        !(structure_changed(ancestor, left, prefix) || structure_changed(ancestor, right, prefix))) continue;
    Conflict choice;
    const auto package = [](const RecordMap &records, Value &out) {
      if (records.empty()) return true;
      std::string bytes;
      if (!encode_revision({std::string(64, '0'), {}, records}, bytes)) return false;
      out = std::move(bytes);
      return true;
    };
    if (!package(ancestor, choice.base) || !package(left, choice.local) || !package(right, choice.remote))
      return fail(error, "Scene conflict exceeds the collaboration limit");
    for (auto it = preview.records.lower_bound(prefix);
         it != preview.records.end() && it->first.compare(0, prefix.size(), prefix) == 0;)
      it = preview.records.erase(it);
    for (auto it = preview.conflicts.lower_bound(prefix);
         it != preview.conflicts.end() && it->first.compare(0, prefix.size(), prefix) == 0;)
      it = preview.conflicts.erase(it);
    preview.conflicts.emplace(prefix + "structure", std::move(choice));
  }
  return true;
}

}  // namespace

bool collaboration_id(const std::string &id) {
  return id.size() == 32 && id.find_first_not_of("0123456789abcdef") == std::string::npos;
}

std::string new_collaboration_id() {
  std::random_device random;
  const char digits[] = "0123456789abcdef";
  std::string id;
  id.reserve(32);
  std::uniform_int_distribution<unsigned> byte(0, 255);
  for (int i = 0; i < 16; ++i) {
    const unsigned v = byte(random);
    id += digits[v >> 4];
    id += digits[v & 15];
  }
  return id;
}

Value record_value(const RecordMap &records, const std::string &key) {
  const auto it = records.find(key);
  if (it == records.end()) return {};
  return it->second;
}

Edit record_difference(const RecordMap &before, const RecordMap &after) {
  Edit edit;
  auto a = before.begin();
  auto b = after.begin();
  while (a != before.end() || b != after.end()) {
    if (b == after.end() || (a != before.end() && a->first < b->first)) {
      edit.changes.push_back({a->first, a->second, {}});
      ++a;
    }
    else if (a == before.end() || b->first < a->first) {
      edit.changes.push_back({b->first, {}, b->second});
      ++b;
    }
    else {
      if (a->second != b->second) edit.changes.push_back({a->first, a->second, b->second});
      ++a;
      ++b;
    }
  }
  return edit;
}

bool Project::adopt(Revision revision, std::string &error) {
  const auto id = record_value(revision.records, project_key);
  if (!id || !collaboration_id(*id) || (!project_id_.empty() && *id != project_id_))
    return fail(error, "Revision belongs to another project");
  project_id_ = *id;
  records_ = std::move(revision.records);
  return true;
}

bool Project::open(std::string &error) {
  if (!store_.open(error)) return false;
  if (store_.head().empty()) return true;
  Revision head;
  return store_.read_revision(store_.head(), head, error) && adopt(std::move(head), error);
}

bool Project::create(const std::string &id, const std::string &name, std::string &error) {
  if (!store_.head().empty() || !collaboration_id(id) || name.empty() || name.size() > 256)
    return fail(error, "Use an empty replica and a project name");
  Revision revision;
  return store_.commit({{project_key, id}, {"project/name", name}}, revision, error) && adopt(std::move(revision), error);
}

bool Project::prepare_edit(const Edit &edit, RecordMap &out, std::string &error) const {
  if (project_id_.empty() || !matches_before(edit, [this](const std::string &key) { return record_value(records_, key); }))
    return fail(error, "Edit no longer matches the committed project");
  RecordMap next = records_;
  for (const Change &change : edit.changes) {
    if (change.key == project_key) return fail(error, "Project identity is immutable");
    if (change.after) next[change.key] = *change.after;
    else next.erase(change.key);
  }
  if (!revision_fits(1, next)) return fail(error, "Shared snapshot exceeds 64 MiB or 65,536 records");
  out = std::move(next);
  return true;
}

bool Project::apply(const Edit &edit, std::string &error, const std::string &expected) {
  RecordMap next;
  if (!prepare_edit(edit, next, error)) return false;
  if (!expected.empty() && revision_id({store_.head()}, next) != expected)
    return fail(error, "Peer's edit does not match its declared revision");
  Revision revision;
  return store_.commit(next, revision, error) && adopt(std::move(revision), error);
}

bool Project::contains(const std::string &local, const std::string &ancestor, std::string &error) const {
  error.clear();
  if (ancestor.empty()) return true;
  std::vector<std::string> pending;
  if (!local.empty()) pending.push_back(local);
  std::set<std::string> visited;
  while (!pending.empty()) {
    std::string item = std::move(pending.back());
    pending.pop_back();
    if (item == ancestor) return true;
    if (!visited.insert(item).second) continue;
    if (visited.size() > 10000) return fail(error, "Revision history exceeds the session limit");
    std::vector<std::string> parents;
    if (!store_.read_parents(item, parents, error)) return false;
    pending.insert(pending.end(), parents.begin(), parents.end());
  }
  return false;
}

bool Project::integrate(const std::string &remote, MergeResult &preview, std::string &error) {
  Revision revision;
  if (!store_.read_revision(remote, revision, error)) return false;
  const auto id = record_value(revision.records, project_key);
  if (!id || !collaboration_id(*id) || (!project_id_.empty() && *id != project_id_))
    return fail(error, "Peer announced a revision from another project");
  if (contains(store_.head(), remote, error)) {
    preview = {};
    return true;
  }
  if (!error.empty() || !store_.merge(remote, preview, error)) return false;
  if (!preview.base.empty() && preview.base != store_.head() && preview.base != remote) {
    Revision base, local;
    if (!store_.read_revision(preview.base, base, error) || !store_.read_revision(store_.head(), local, error) ||
        !structural_conflicts(base, local, revision, preview, error)) return false;
  }
  if (!preview.conflicts.empty()) return true;
  return resolve(preview, {}, error);
}

bool Project::resolve(const MergeResult &preview, const std::map<std::string, Value> &choices, std::string &error) {
  if (preview.conflicts.count(project_key) || choices.count(project_key))
    return fail(error, "Project identity cannot be merged");
  Revision result;
  const auto structural = [](const std::string &key) {
    return key.compare(0, 7, "scenes/") == 0 && key.size() > 10 &&
           key.compare(key.size() - 10, 10, "/structure") == 0;
  };
  if (std::any_of(preview.conflicts.begin(), preview.conflicts.end(),
                  [&](const auto &entry) { return structural(entry.first); })) {
    if (choices.size() != preview.conflicts.size()) return fail(error, "Choose a version for every conflict");
    RecordMap records = preview.records;
    for (const auto &entry : choices) {
      const auto conflict = preview.conflicts.find(entry.first);
      if (conflict == preview.conflicts.end()) return fail(error, "Unknown conflict");
      if (!structural(entry.first)) {
        if (entry.second) records[entry.first] = *entry.second;
        else records.erase(entry.first);
        continue;
      }
      if (entry.second != conflict->second.base && entry.second != conflict->second.local &&
          entry.second != conflict->second.remote) return fail(error, "Choose a complete scene version");
      if (!entry.second) continue;
      Revision scene;
      const std::string prefix = entry.first.substr(0, entry.first.size() - 9);
      if (!decode_revision(*entry.second, scene)) return fail(error, "Invalid scene conflict payload");
      for (auto &record : scene.records) {
        if (record.first.compare(0, prefix.size(), prefix) != 0) return fail(error, "Invalid scene conflict record");
        records.emplace(record.first, std::move(record.second));
      }
    }
    if (!revision_fits(2, records)) return fail(error, "Merged snapshot exceeds 64 MiB or 65,536 records");
    return store_.reconcile(preview.local, preview.remote, records, result, error) && adopt(std::move(result), error);
  }

  // A fast-forward always keeps the already-validated imported revision.
  const bool divergent = preview.base != preview.local && preview.base != preview.remote;
  if (divergent) {
    if (choices.empty()) {
      if (!revision_fits(2, preview.records)) return fail(error, "Merged snapshot exceeds 64 MiB or 65,536 records");
    }
    else {
      RecordMap resolved = preview.records;
      for (const auto &entry : choices) {
        if (entry.second) resolved[entry.first] = *entry.second;
        else resolved.erase(entry.first);
      }
      if (!revision_fits(2, resolved)) return fail(error, "Merged snapshot exceeds 64 MiB or 65,536 records");
    }
  }
  return store_.resolve(preview, choices, result, error) && adopt(std::move(result), error);
}

}  // namespace bl::collab
