// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "blockout_object.h"
#include <utility>

namespace bl {

namespace blockout {
struct FinishedSection {
  uint64_t hash = 0;
  MeshPtr mesh;
  Faces faces;
  std::vector<std::string> slots;
  MeshPtr collider_input;
};
struct SectionCache {
  std::shared_ptr<const FinishedSection> last;
};
}  // namespace blockout

// Section anchors retain the transform hierarchy and build settings, never a
// second rendered mesh. Keys are local to the joined object, including copies.
struct BlockoutSection : ComponentBase<BlockoutSection> {
  static constexpr const char *kName = "BlockoutSection";
  // The original is part of the editable document. The last rebuild is only
  // a worker cache. A clone may reuse it if the complete input key matches.
  MeshPtr original;
  std::vector<MaterialPtr> materials;
  std::string input_key, origins;
  std::shared_ptr<blockout::SectionCache> cache = std::make_shared<blockout::SectionCache>();
  std::string key;
  float cell = 0.1f;
  int method = 0, detail = 1;
  void reflect(Reflector &r) override;
  blockout::Settings settings() const;
};

// A joined room's thickness and handle distances remain in its original frame.
Mat4 blockout_section_matrix(const GameObject &piece, const GameObject &owner);

struct CutTarget {
  std::string key, name;
  bool touching = false, current = false;
};
std::vector<CutTarget> blockout_cut_targets(const GameObject &piece);
bool blockout_scope_contains(const std::string &scope, const std::string &key);
GameObject *join_editable_sections(Scene &scene, const std::vector<uint64_t> &owners,
                                   const std::string &name, std::string &error);
// Only the volume calculation needs a Boolean. Its inputs are immutable, and
// its result is a point, so the editable surface stays in the preview scene.
struct BlockoutJoinVolume {
  std::vector<std::pair<MeshPtr, Mat4>> inputs;
  Vec3 center;
  bool build();
};
bool center_blockout_join(GameObject &joined, bool volume, std::string &notice, std::string &error,
                          BlockoutJoinVolume *job = nullptr, const Vec3 *computed = nullptr);

namespace blockout {
struct Section {
  std::string key;
  Settings settings;
  Mat4 frame;
  uint64_t owner = 0, modifiers_hash = 0;
  std::vector<std::shared_ptr<const Component>> modifiers;
  MeshPtr original;
  std::vector<std::string> slots;
  std::string input_key, origins;
  std::shared_ptr<SectionCache> cache;
  // Output belongs to this snapshot alone. A shared cache can already hold
  // a different build when the editor accepts this one.
  mutable MeshPtr evaluated;
  bool needs_collider_input = false;
};
void land_section_colliders(GameObject &owner, const std::vector<Piece> &pieces);
std::shared_ptr<const Section> section_snapshot(const GameObject &g, const BlockoutSection &marker, const Mat4 &frame);
MaterialPtr section_material(const GameObject &owner, const std::string &slot);
bool build_surface(const std::vector<Piece> &pieces, const Settings &settings, const BlockoutSurface &surface,
                   Mesh &out, Faces &faces, Report &report, std::vector<std::string> &slots,
                   Cache *cache = nullptr, const std::atomic<bool> *cancel = nullptr);
void assign_section(const GameObject &piece, const std::shared_ptr<const Section> &section,
                    std::vector<Piece> &out, size_t first);
bool build_sections(const std::vector<Piece> &pieces, const Settings &settings, Mesh &out,
                    Faces *faces, Report *report, const std::atomic<bool> *cancel,
                    const BlockoutSurface *surface = nullptr, std::vector<std::string> *slots = nullptr,
                    Scene *bind = nullptr);
}  // namespace blockout
}  // namespace bl
