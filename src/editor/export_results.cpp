// SPDX-License-Identifier: GPL-2.0-or-later
#include "export_results.h"

#include "../image/lightmap_export.h"
#include "../image/texture_export.h"
#include "ui.h"

#include <algorithm>
#include <limits>

namespace bl::export_results {

static void estimate(Result &result, uint32_t width, uint32_t height, unsigned planes, bool hdr) {
  const uint64_t stride = (hdr ? 16u : 4u) * planes;
  const uint64_t pixels = uint64_t(width) * height;
  if (pixels > std::numeric_limits<uint64_t>::max() / stride) return;
  result.runtime_bytes = pixels * stride;
  result.runtime_basis = hdr ? "RGBA32F, base level" : "RGBA8, base level";
}

void Delivery::record(uint64_t ticket, const Result &result) {
  if (ticket != revision) return;
  actual = result;
  queued = false;
}

void Delivery::sent(uint64_t ticket) {
  if (ticket == revision && actual.transfer_bytes) queued = true;
}

Result texture(const image_export::TextureCopy &copy) {
  using image_export::Format;
  Result result;
  if (!copy.payload.error.empty() || copy.payload.bytes.empty()) {
    result.reason = copy.payload.error.empty() ? copy.decision.message : copy.payload.error;
    return result;
  }
  const auto &options = copy.options;
  if (copy.size.width <= 0 || copy.size.height <= 0) return result;
  switch (options.format) {
    case Format::PNG:
      result.fields = {"", "PNG", "level " + std::to_string(options.png_level)};
      break;
    case Format::JPEG:
      result.fields = {"", "JPEG", "quality " + std::to_string(options.jpeg_quality)};
      break;
    case Format::EXR:
      result.fields = {"", "EXR", "ZIP"};
      break;
    default: return result;
  }
  result.fields.resolution = std::to_string(copy.size.width) + " x " + std::to_string(copy.size.height);
  result.transfer_bytes = copy.payload.bytes.size();
  estimate(result, copy.size.width, copy.size.height, 1, options.format == Format::EXR);
  return result;
}

Result lightmap(const image_export::LightmapCopy &copy, const ll125::AtlasPage &page, const Fields &settings) {
  Result result;
  result.reason = copy.error;
  if (!copy.error.empty() || !page.width || !page.height) return result;
  if (!copy.atlas.empty()) {
    result.fields = {"", "BAP1 linear HDR", "uncompressed"};
    result.transfer_bytes = copy.atlas.size();
  } else if (!copy.color.empty()) {
    result.fields = {"", "EXR", settings.compression == "0" ? "uncompressed" : "ZIP"};
    result.transfer_bytes = copy.color.size() + copy.direction.size() + copy.mask.size();
  } else {
    return result;
  }
  result.fields.resolution = std::to_string(page.width) + " x " + std::to_string(page.height);
  const unsigned planes = 1 + !!(page.flags & ll125::AtlasDirection) + !!(page.flags & ll125::AtlasMask);
  estimate(result, page.width, page.height, planes, true);
  return result;
}

static std::string bytes(std::optional<uint64_t> count) {
  return count ? std::to_string(*count) + " bytes" : "unknown";
}

std::vector<std::string> describe(const Fields &inherited, const Fields &overrides, const Result &actual) {
  std::vector<std::string> lines;
  auto field = [&](const char *name, std::string Fields::*key) {
    const auto &base = inherited.*key;
    const auto &choice = overrides.*key;
    const auto &output = actual.fields.*key;
    const std::string source = base.empty() ? "auto" : base;
    lines.push_back(std::string(name) + "   Inherited " + source + "   Requested " +
                    (choice.empty() ? source : choice) + "   Actual " + (output.empty() ? "unknown" : output));
  };
  field("Resolution", &Fields::resolution);
  field("Format", &Fields::format);
  field("Compression", &Fields::compression);
  if (!actual.reason.empty()) lines.push_back("Fallback or refusal   " + actual.reason);
  lines.push_back("Transfer payload   " + bytes(actual.transfer_bytes));
  lines.push_back("Estimated runtime memory   " + bytes(actual.runtime_bytes));
  if (actual.runtime_bytes && !actual.runtime_basis.empty()) lines.back() += " (" + actual.runtime_basis + ")";
  return lines;
}

bool draw(ui::Context &ui, ui::Layout &layout, const char *title, const Fields &inherited,
          Fields &overrides, const Result &actual) {
  ui.push_id(title);
  ui.label(layout.row(), title, ui.theme.text_bright);
  bool changed = false;
  auto reset = [&](const char *label, std::string &value) {
    if (!ui.button_enabled(layout.row(), label, !value.empty(), "Already inherited.")) return;
    value.clear();
    changed = true;
  };
  reset("Inherit resolution", overrides.resolution);
  reset("Inherit format", overrides.format);
  reset("Inherit compression", overrides.compression);
  const int width = std::max(1, layout.area.w - layout.indent);
  for (const auto &line : describe(inherited, overrides, changed ? Result{} : actual)) {
    for (const auto &span : ui.wrap_lines(line, width))
      ui.label(layout.row(), line.substr(span.first, span.second - span.first));
  }
  ui.pop_id();
  return changed;
}

}  // namespace bl::export_results
