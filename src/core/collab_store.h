// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace bl::collab {
using RecordMap = std::map<std::string, std::string>;
struct Revision {
  std::string id;
  std::vector<std::string> parents;
  RecordMap records;
};
using Value = std::optional<std::string>; // absent denotes a deletion
struct Conflict {
  Value base, local, remote;
};
struct MergeResult {
  std::string base, local, remote;
  RecordMap records;
  std::map<std::string, Conflict> conflicts;
  std::vector<std::string> bases; // all best common ancestors, base is the first
};

// Returns empty on invalid or oversized input.
std::string revision_id(const std::vector<std::string> &parents, const RecordMap &records);

class Store {
 public:
  // root is the private metadata directory. Use one instance per caller.
  explicit Store(std::filesystem::path root);
  bool open(std::string &error);
  const std::string &head() const { return head_; }
  bool commit(const RecordMap &records, Revision &out, std::string &error);
  bool read_revision(const std::string &id, Revision &out, std::string &error) const;
  bool read_parents(const std::string &id, std::vector<std::string> &out, std::string &error,
                    const std::string &project = {}) const;
  // Parent-first import leaves the local head unchanged.
  bool import_revision(const Revision &revision, std::string &error);
  // Preview against current head. resolve rechecks the preview and publishes atomically.
  bool merge(const std::string &remote, MergeResult &out, std::string &error) const;
  bool resolve(const MergeResult &preview, const std::map<std::string, Value> &choices,
               Revision &out, std::string &error);

  // Publish the full result of a domain-specific reconciliation against two known tips.
  bool reconcile(const std::string &expected_local, const std::string &remote, const RecordMap &records,
                 Revision &out, std::string &error);

  // The guest journal is a separate atomically replaced record, not a published revision.
  bool read_draft(std::string &bytes, std::string &error) const;
  bool write_draft(const std::string &bytes, const std::string &expected, std::string &error);

 private:
  std::filesystem::path root_;
  std::string head_;
  bool opened_ = false;
};
} // namespace bl::collab
