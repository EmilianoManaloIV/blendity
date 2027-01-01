// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../core/project_settings.h"
#include "reference_identity.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace bl::reference_filters {

// Advertised by the connected adapter, independent of the current selection.
struct Capabilities {
  bool layer = false, collection = false, prefab = false, visibility = false;
};

struct Metadata {
  std::vector<std::string> layers, collections;
  std::string prefab;
  std::optional<bool> visible;
};

struct Option {
  std::string_view key, label;
  std::string value;
};

// Empty clears an override. Commit the edited store through the project settings writer.
bool edit(project_settings::Store &settings, Capabilities supported, std::string_view key,
          std::string_view value);

enum class Decision { Include, Filtered, Skip };

// Take one snapshot per inventory. Rebuild after a settings or connection change.
class Filters {
 public:
  Filters(const project_settings::Store &settings, Capabilities supported);
  const std::vector<Option> &options() const { return options_; }

  // Keep filtered placements in the inventory so removing a filter restores the same instance.
  Decision evaluate(const reference_identity::Placement &placement, const Metadata &metadata) const;

 private:
  std::vector<Option> options_;
};

}  // namespace bl::reference_filters
