// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "ll125_transport.h"
#include "ll125_presets.h"
#include <memory>
#include <vector>

namespace bl {
class Scene;
struct LightingData;
struct Material;
struct Json;
struct JsonWriter;

namespace ll125 {

bool asset_surface(const Material &material, JsonWriter &out);

// One per peer. Stage at most one object per tick, confirm on application receipt.
class AssetAdapter {
 public:
  AssetAdapter();
  explicit AssetAdapter(std::size_t cache_bytes);
  ~AssetAdapter();
  AssetAdapter(AssetAdapter &&) noexcept;
  AssetAdapter &operator=(AssetAdapter &&) noexcept;
  bool tick(Scene &, const LightingData *, const Offer &, const Binding &, net::Server &,
            int client, TransferQueue *);
  bool ack(const Json &line);
  uint64_t pending() const;
  // Reconfigure only between receipts, preserving the peer's resource IDs.
  bool configure(const presets::Preset &preset, std::size_t cache_limit);
  void selection(const std::vector<uint64_t> &ids);
  void focus(int x, int z);
  void clear_focus();

 private:
  struct State;
  std::size_t cache_bytes_;
  std::unique_ptr<State> state_;
};

}  // namespace ll125
}  // namespace bl
