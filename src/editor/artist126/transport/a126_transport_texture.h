// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "a126_transport_queue.h"

#include <functional>

namespace bl { struct Bitmap; }

namespace bl::artist126::transport {

using TextureEncoder = std::function<std::string(const Bitmap &)>;

// Work on the encoder thread. The supplied encoder receives reduced RGBA in
// the same representation as the source. Return null for an unavailable or
// unnecessary preview. The caller selects the final format and quality.
Bytes texture_preview(const Bitmap &source, size_t preview_edge, const TextureEncoder &encode);

// A negotiated peer sees the small preview before the supplied exact bytes.
// Any preview failure falls back to the final. The queue owns shared bytes
// until the complete frame(s) are sent or superseded.
bool queue_texture(Queue &queue, Key key, uint64_t revision, const Bitmap &source, Bytes final,
                   size_t preview_edge, const TextureEncoder &encode);

}  // namespace bl::artist126::transport
