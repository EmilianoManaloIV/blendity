// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../image/export_preferences.h"

#include <cstdint>
#include <optional>
#include <vector>

namespace bl::ui {
class Context;
struct Layout;
}
namespace bl::image_export {
struct TextureCopy;
struct LightmapCopy;
}
namespace bl::ll125 {
struct AtlasPage;
}

namespace bl::export_results {

using export_preferences::Fields;

// Only use evidence for the current asset, target and revision. Empty means unknown.
struct Result {
  Fields fields;
  std::string reason;
  std::optional<uint64_t> transfer_bytes, runtime_bytes;
  std::string runtime_basis;
};

// One entry per live peer and texture key. Access only under the transport lane lock.
struct Delivery {
  uint64_t revision = 0;
  Result actual;
  bool queued = false;
  void record(uint64_t ticket, const Result &result);
  void sent(uint64_t ticket);
};

Result texture(const image_export::TextureCopy &copy);
// Pass the same immutable page and resolved settings used for export_lightmap.
Result lightmap(const image_export::LightmapCopy &copy, const ll125::AtlasPage &page, const Fields &settings);
std::vector<std::string> describe(const Fields &inherited, const Fields &overrides, const Result &actual);

// Use a unique title within the current UI scope. Persist cleared fields and
// discard previous results when this returns true.
bool draw(ui::Context &ui, ui::Layout &layout, const char *title, const Fields &inherited,
          Fields &overrides, const Result &actual = {});

}  // namespace bl::export_results
