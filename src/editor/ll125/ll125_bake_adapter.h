// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "ll125_pages.h"
#include "../artist126/lighting/a126_lighting_atlas.h"
#include "ll125_routing.h"
#include "ll125_transport.h"

namespace bl {
class Scene;
struct Json;
namespace ll125 {

// One per connection. The editor supplies a complete snapshot and a fresh route
// decision, including origin, local protection and lighting freshness checks.
class BakeAdapter {
 public:
  std::string submit(Scene &scene, const LightingData &data, const BakeRequest &request,
                     float density, uint32_t padding, const Binding &binding,
                     const Offer &offer, TransferQueue &queue,
                     const std::function<bool(uint64_t)> &allow = {});
  const std::string &last_export() const { return last_export_; }
  uint64_t pending() const { return pending_; }
  void check_pending(TransferQueue &queue, const std::function<bool(uint64_t)> &allow);
  bool receipt(uint64_t revision, bool applied);
  bool ack(const Json &line);
  // Never initiate an import on connection. Retire assignments on source removal.
  bool tick(Scene &, const LightingData *, const Offer &, const Binding &,
            net::Server &, int, TransferQueue *, const std::function<bool(uint64_t)> &allow = {});

 private:
  std::string last_export_;
  Binding binding_;
  BakeTransfer transfer_;
  artist126::lighting::AtlasHistory confirmed_atlas_, staged_atlas_;
  std::map<uint64_t, uint64_t> confirmed_geometry_, staged_geometry_;
  std::vector<uint64_t> pending_owners_;
  uint64_t pending_ = 0;
  bool assigned_ = false, clearing_ = false;
};
}  // namespace ll125
}  // namespace bl
