// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <utility>

namespace bl::artist126::material {

// Keep the existing Link::textures key format, including the decode intent.
inline std::string map_key(const std::string &path, bool data) {
  return path + (data ? "|data" : "|color");
}

struct MapRequest {
  std::string binding, material, channel, resource;
  uint64_t revision = 0;
  bool preview = false;
  uint64_t attempt = 0;

  bool same_source(const MapRequest &other) const {
    return revision == other.revision && binding == other.binding && material == other.material &&
           channel == other.channel && resource == other.resource;
  }
};

// One instance per scoped binding and channel. Call on the apply thread after
// validating session and decoding. A preview never replaces the saved image.
template<class Image> class MapSlot {
 public:
  using Handle = std::shared_ptr<const Image>;

  bool request(MapRequest next) {
    if (next.binding.empty() || next.material.empty() || next.channel.empty() ||
        next.resource.empty() || !next.revision || next.revision < wanted_.revision) return false;
    if (wanted_.revision && (next.binding != wanted_.binding || next.channel != wanted_.channel)) return false;
    if (next.revision == wanted_.revision) {
      if (!next.same_source(wanted_) || complete_ || (next.preview && !wanted_.preview)) return false;
      if (next.preview == wanted_.preview && (!retry_ || next.attempt <= wanted_.attempt)) return false;
    } else {
      preview_.reset();
    }
    wanted_ = std::move(next);
    complete_ = retry_ = false;
    return true;
  }

  bool deliver(const MapRequest &ticket, Handle image) {
    if (complete_ || retry_ || !ticket.revision || !ticket.same_source(wanted_) ||
        ticket.preview != wanted_.preview || ticket.attempt != wanted_.attempt ||
        (ticket.preview && preview_)) return false;
    if (!image) {
      retry_ = true;
      return false;
    }
    if (ticket.preview) {
      preview_ = std::move(image);
    } else {
      saved_ = std::move(image);
      preview_.reset();
      complete_ = true;
    }
    return true;
  }

  bool retry_needed() const { return retry_; }
  Handle displayed() const { return preview_ ? preview_ : saved_; }
  Handle saved() const { return saved_; }

 private:
  MapRequest wanted_;
  Handle preview_, saved_;
  bool complete_ = false, retry_ = false;
};

}  // namespace bl::artist126::material
