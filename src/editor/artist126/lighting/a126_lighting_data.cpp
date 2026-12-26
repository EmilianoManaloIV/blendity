// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_lighting_data.h"
#include <utility>

namespace bl::artist126::lighting {

PageStatus read_bound_page(const std::vector<uint8_t> &bytes, uint64_t expected_page_content,
                           const LightmapBinding &incoming, const LightmapBinding &current,
                           BindingLimits limits, PageSupport support, ll125::AtlasPage &out) {
  if (!binding_matches(incoming, current, limits)) return PageStatus::BindingMismatch;
  if (!support.hdr) return PageStatus::UnsupportedPlane;

  ll125::AtlasPage candidate;
  if (!ll125::decode_atlas(bytes, expected_page_content, candidate)) return PageStatus::InvalidPage;
  if (((candidate.flags & ll125::AtlasDirection) && !support.direction) ||
      ((candidate.flags & ll125::AtlasMask) && !support.mask))
    return PageStatus::UnsupportedPlane;

  out = std::move(candidate);
  return PageStatus::Ready;
}

}  // namespace bl::artist126::lighting
