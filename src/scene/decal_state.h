// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "scene.h"
#include <array>
namespace bl {
struct SurfaceDecal : ComponentBase<SurfaceDecal> {
  static constexpr const char *kName = "Decal";
  std::array<TextureRef, 8> maps{};
  bool channels[8] = {true, true, true, true, true, true, true, true};
  int mode = 0, output = 0, reach = 0, resolution = 512, layer = 0;
  bool frozen = false, shared = false, first = true, backfaces = false, generate = false, visible = true;
  float width = 1, height = 1, depth = 0.5f, angle = 85, offset = 0.002f, opacity = 1, strength = 1;
  std::string targets, exclude, status, anchor;
  int policy = 0;
  bool fallback_approved = false, needs_approval = false;
  MeshPtr fallback_preview;
  std::string fallback_targets;
  std::shared_ptr<struct DecalPreviewBatch> preview; // transient, no scene references
  void projection_edited(int old_mode);
  void reflect(Reflector &r) override;
};
// Original references survive undo and file reload while a UV stack is active.
struct DecalBase : ComponentBase<DecalBase> {
  static constexpr const char *kName = "DecalBase";
  std::vector<MaterialPtr> materials;
  MeshPtr original, derived;
  std::string generated, layers;
  // Material references after each non-final UV layer, in slot order.
  std::vector<MaterialPtr> prefixes;
  std::vector<MaterialPtr> last_output; // independent snapshot for in-place edits
  void reflect(Reflector &r) override {
    if (r.all_fields()) {
      r.material_list("Original Materials", materials);
      r.mesh("Before Unwrap", original);
      r.mesh("Generated Unwrap", derived);
      r.text("Generated Slots", generated);
      r.text("Decal Layer IDs", layers);
      r.material_list("Intermediate Materials", prefixes);
    }
  }
};
} // namespace bl
