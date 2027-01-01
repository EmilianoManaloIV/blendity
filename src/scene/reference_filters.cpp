// SPDX-License-Identifier: GPL-2.0-or-later
#include "reference_filters.h"

#include <algorithm>

namespace bl::reference_filters {
namespace {
struct Field {
  std::string_view key, label;
  bool Capabilities::*supported;
};

constexpr Field fields[] = {
    {"reference_layer", "Layer", &Capabilities::layer},
    {"reference_collection", "Collection", &Capabilities::collection},
    {"reference_prefab", "Prefab", &Capabilities::prefab},
    {"reference_visibility", "Visibility", &Capabilities::visibility},
};

bool contains(const std::vector<std::string> &names, const std::string &value)
{
  return std::find(names.begin(), names.end(), value) != names.end();
}

bool matches(const Option &option, const Metadata &row)
{
  if (option.value.empty()) return true;
  if (option.key == "reference_layer") return contains(row.layers, option.value);
  if (option.key == "reference_collection") return contains(row.collections, option.value);
  if (option.key == "reference_prefab") return row.prefab == option.value;
  if (option.value == "all") return true;
  return row.visible && option.value == (*row.visible ? "visible" : "hidden");
}
}  // namespace

bool edit(project_settings::Store &settings, Capabilities supported, std::string_view key,
          std::string_view value)
{
  for (const auto &field : fields) {
    if (field.key != key || !(supported.*field.supported)) continue;
    return value.empty() ? settings.reset(key) : settings.set(key, value);
  }
  return false;
}

Filters::Filters(const project_settings::Store &settings, Capabilities supported)
{
  for (const auto &field : fields)
    if (supported.*field.supported)
      options_.push_back({field.key, field.label, settings.get(field.key)});
}

Decision Filters::evaluate(const reference_identity::Placement &placement, const Metadata &metadata) const
{
  if (placement.placement.empty() || placement.mesh.empty()) return Decision::Skip;
  for (const auto &option : options_)
    if (!matches(option, metadata)) return Decision::Filtered;
  return Decision::Include;
}

}  // namespace bl::reference_filters
