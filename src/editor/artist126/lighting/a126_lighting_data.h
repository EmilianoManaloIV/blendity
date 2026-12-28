// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "a126_lighting_binding.h"
#include "../../../scene/ll125/ll125_atlas.h"

namespace bl::artist126::lighting {

struct PageSupport {
  bool hdr = false, direction = false, mask = false;
};

enum class PageStatus { Ready, BindingMismatch, UnsupportedPlane, InvalidPage };

// Check the independent native binding and the existing BAP1 content ID before
// replacing out. The receiver supplies the same current manifest used to bind
// the renderer. Direction W is its divisor and shadow mask W is channel four.
PageStatus read_bound_page(const std::vector<uint8_t> &bytes, uint64_t expected_page_content,
                           const LightmapBinding &incoming, const LightmapBinding &current,
                           BindingLimits limits, PageSupport support, ll125::AtlasPage &out);

}  // namespace bl::artist126::lighting
