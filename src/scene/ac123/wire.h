// SPDX-License-Identifier: GPL-2.0-or-later
// ADR 0203. All public geometry is in native owner space, in metres.
#pragma once

#include "model.h"

namespace bl::ac123 {

// Largest value representable in a v2 offer. A complete part set hits
// the JSON byte budget well before this, even with the smallest shape.
inline constexpr int kWireParts = 65535;
inline constexpr int kWireBytes = 1024 * 1024;
struct WireCaps {
  int version = 0;  // 0 means use the existing single / cc1 path.
  bool metadata = false;
  bool hull = false, trigger = false, material = false, filter = false, mixed = false, moving = false;
  int parts = kWireParts, vertices = 64, triangles = 124;
  int bytes = kWireBytes;  // Max JSON bytes excluding LF. Minimum 256 reserves room for retirement.
};
WireCaps wire_caps(const std::string &hello);

enum class WireOp { Set, Remove, Unavailable };
struct WireEvent {
  uint64_t owner = 0, seq = 0, source = 0;
  WireOp op = WireOp::Set;
  bool moving = false;
  std::vector<Part> parts;  // Resolved properties. Absent layer/mask imply 0/all.
  std::string reason;       // Unavailable only.
};
struct WireResult {
  std::string line;  // No LF. Empty for invalid input. Unsupported events produce a retirement.
  std::string error;
  bool unsupported = false;
};

// Only pass installed cc2 snapshots or explicit retirements. Keep preview failures off the wire.
// For a legacy peer this returns the existing bare "none" clear, never a replacement primitive.
WireResult wire_encode(const WireEvent &event, const WireCaps &caps);
// Decode v2 only. Leaves event unchanged on failure. Stream ordering belongs to the caller.
bool wire_decode(const std::string &line, WireEvent &event, std::string &error);

}  // namespace bl::ac123
