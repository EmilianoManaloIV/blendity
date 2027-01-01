// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "hub_editors.h"
#include "project_settings.h"
#include "releases.h"

namespace bl::hub_versions {

enum class Status { Error, Ready, Choose };

class Plan {
 public:
  Status status = Status::Error;
  std::string preferred;
  bool install_original = false;
  bool incompatible_original = false;
  std::vector<hub_editors::Editor> options;

  // Release discovery may finish after the local inventory is already visible.
  void check_releases(const std::vector<releases::Release> &available);
  const hub_editors::Editor *selected() const;
  bool select(const std::string &executable);
  bool requires_backup_offer() const;
  // Discard the plan on cancel. Only call after explicit selection and the backup decision.
  bool remember();

 private:
  friend Plan resolve(const std::string &, const std::vector<hub_editors::Editor> &,
                      const std::vector<releases::Release> &);
  project_settings::Store settings_;
  std::string project_, chosen_, sidecar_;
  bool explicit_choice_ = false;
};

// Use the recognized project folder for both project and scene opens. No network or writes.
Plan resolve(const std::string &project, const std::vector<hub_editors::Editor> &installed,
             const std::vector<releases::Release> &available = {});

}  // namespace bl::hub_versions
