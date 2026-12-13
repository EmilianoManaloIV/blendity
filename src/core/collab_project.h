// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "collab_session.h"
#include "collab_store.h"

namespace bl::collab {

/* Own this object on one background thread. A project replica does not write
 * into the application's asset or scene directories. */
class Project {
public:
  explicit Project(std::filesystem::path directory) : store_(std::move(directory)) {}

  bool open(std::string &error);
  bool create(const std::string &id, const std::string &name, std::string &error);
  bool apply(const Edit &edit, std::string &error, const std::string &expected = {});
  bool prepare_edit(const Edit &edit, RecordMap &out, std::string &error) const;
  bool integrate(const std::string &remote, MergeResult &preview, std::string &error);
  bool resolve(const MergeResult &preview, const std::map<std::string, Value> &choices, std::string &error);
  bool contains(const std::string &local, const std::string &ancestor, std::string &error) const;

  const std::string &id() const { return project_id_; }
  const std::string &head() const { return store_.head(); }
  const RecordMap &records() const { return records_; }
  Store &store() { return store_; }

private:
  bool adopt(Revision revision, std::string &error);

  Store store_;
  std::string project_id_;
  RecordMap records_;
};

Value record_value(const RecordMap &records, const std::string &key);
Edit record_difference(const RecordMap &before, const RecordMap &after);
bool collaboration_id(const std::string &id);
std::string new_collaboration_id();

}  // namespace bl::collab
