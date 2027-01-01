// SPDX-License-Identifier: GPL-2.0-or-later
#include "blockout_pair.h"
#include "blockout_object.h"
#include "blockout_partition.h"
#include "blockout_extract.h"
#include <unordered_map>

namespace bl::blockout_pair {

Pair resolve(const Scene &scene, const GameObject &member) {
  if (!member.blockout_peer || member.blockout_peer == member.id) return {};
  GameObject *self = scene.find(member.id);
  GameObject *peer = scene.find(member.blockout_peer);
  if (self != &member || !peer || peer->blockout_peer != member.id) return {};
  auto is_source = [](GameObject *g) { return blockout_partition_group(*g) || g->get<Blockout>() || (g->get<BlockoutPiece>() && !g->mesh_filter()); };
  Pair pair = is_source(self) ? Pair{self, peer} : Pair{peer, self};
  if (!is_source(pair.source) || pair.mesh->get<Blockout>() || pair.mesh->get<BlockoutPiece>() || !pair.mesh->mesh_filter()) return {};
  return pair;
}

bool complete_surface(const GameObject &source) {
  const auto *block = source.get<Blockout>();
  const auto *filter = source.mesh_filter();
  if (!block || !block->enabled || !filter || !filter->mesh || filter->mesh->face_offsets.size() < 2) return false;
  const auto &s = block->state;
  return s.hash_valid && s.faces_hash == s.hash && s.faces_mesh == filter->mesh.get() &&
         s.faces_version == filter->mesh->version && s.status.refusal.empty() && s.status.skipped.empty() &&
         !s.status.refused && s.refused.empty() && s.status.stack_failures.empty();
}

namespace {

struct OpeningPart {
  const GameObject *object;
  MeshPtr mesh;
};

bool collect_openings(const GameObject &parent, std::vector<OpeningPart> &parts) {
  const auto *piece = parent.get<BlockoutPiece>();
  const bool opening = piece && piece->enabled && piece->is_styled_opening();
  for (const auto *child : parent.children) {
    if (!child->active || child->get<Blockout>()) continue;
    if (!collect_openings(*child, parts)) return false;
    const auto *leaf = child->get<BlockoutLeaf>();
    if (!opening || !leaf || leaf->hidden || (!leaf->made_by.empty() && leaf->made_by != std::to_string(parent.id)))
      continue;
    const auto *renderer = child->mesh_renderer();
    if (!renderer || !renderer->enabled) continue;
    const auto *mesh = child->evaluated_mesh();
    if (!mesh) return false;
    auto editable = mesh_copy_bare(*mesh);
    editable->touch();
    parts.push_back({child, std::move(editable)});
  }
  return true;
}

// Preserve the local transform chain. Flattening a rotated part under a scaled
// opening into a single transform would discard shear and shift its corners.
GameObject *copy_frame(Scene &scene, const GameObject &source,
                       std::unordered_map<const GameObject *, GameObject *> &frames) {
  const auto found = frames.find(&source);
  if (found != frames.end()) return found->second;
  auto *parent = copy_frame(scene, *source.parent, frames);
  auto *frame = scene.create(source.name + " Parts", parent);
  frame->set_local(source.local());
  frames.emplace(&source, frame);
  return frame;
}

void copy_collider(const GameObject &source, GameObject &mesh) {
  if (const auto *collider = source.get<ColliderComponent>()) {
    auto *copy = static_cast<ColliderComponent *>(mesh.add_component(collider->clone()));
    // Saved compound parts belong to the original, so this mesh cannot restore them.
    if (copy->prior_shape == -2) copy->prior_shape = -1;
  }
}

}  // namespace

GameObject *convert(Scene &scene, GameObject &source) {
  if (scene.find(source.id) != &source || source.blockout_peer || !source.active_in_hierarchy()) return nullptr;
  for (auto *child : source.children)
    if (child->blockout_peer && child->mesh_filter()) return nullptr;
  auto *block = source.get<Blockout>();
  const auto *filter = source.mesh_filter();
  const auto *renderer = source.get<MeshRenderer>();
  if (!renderer || !complete_surface(source)) return nullptr;

  // Snapshot before hiding the source. A worker's last result may predate an edit.
  GameObject::EvaluateNowScope now;
  std::vector<OpeningPart> parts;
  if (!collect_openings(source, parts)) return nullptr;

  // Keep the generated surface and its origin table on the live object, as in Bake to Mesh.
  auto editable = mesh_copy_bare(*filter->mesh);
  editable->touch();
  GameObject *mesh = scene.create(source.name + " Mesh", source.parent);
  mesh->set_local(source.local());
  mesh->add<MeshFilter>()->mesh = std::move(editable);
  mesh->add_component(renderer->clone());
  copy_collider(source, *mesh);
  std::unordered_map<const GameObject *, GameObject *> frames{{&source, mesh}};
  for (auto &part : parts) {
    const auto &original = *part.object;
    auto *parent = copy_frame(scene, *original.parent, frames);
    auto *child = scene.create(original.name, parent);
    child->set_local(original.local());
    child->add<MeshFilter>()->mesh = std::move(part.mesh);
    child->add_component(original.mesh_renderer()->clone());
    copy_collider(original, *child);
  }
  source.blockout_peer = mesh->id;
  mesh->blockout_peer = source.id;
  source.active = false;
  block->state.reapply.capture(scene, source);
  return mesh;
}

bool show(const Scene &scene, GameObject &member, bool show_source) {
  const Pair pair = resolve(scene, member);
  if (!pair.source) return false;
  GameObject *visible = show_source ? pair.source : pair.mesh;
  GameObject *hidden = show_source ? pair.mesh : pair.source;
  // A reparented member below its partner would disappear with it.
  for (GameObject *p = visible->parent; p; p = p->parent)
    if (p == hidden || !p->active) return false;
  if (auto *piece = pair.source->get<BlockoutPiece>()) {
    // The original may carry unrelated lights or nested pieces that must stay visible.
    const bool active = show_source || !pair.source->children.empty();
    if (pair.source->active == active && piece->enabled == show_source && pair.mesh->active != show_source) return false;
    for (auto *child : pair.source->children) {
      auto *leaf = child->get<BlockoutLeaf>();
      if (!leaf || leaf->made_by != std::to_string(pair.source->id)) continue;
      if (!show_source && child->active) child->active = false, leaf->hidden = true;
      if (show_source && leaf->hidden) child->active = true, leaf->hidden = false;
    }
    pair.source->active = active;
    piece->enabled = show_source;
    pair.mesh->active = !show_source;
    return true;
  }
  if (visible->active && !hidden->active) return false;
  const bool was_visible = visible->active, was_hidden = hidden->active;
  visible->active = true;
  hidden->active = false;
  if (blockout_partition_group(*pair.source)) {
    std::string error;
    if (!rebuild_blockout_preview(*blockout_of_piece(*pair.source), error)) {
      visible->active = was_visible;
      hidden->active = was_hidden;
      return false;
    }
  }
  return true;
}

const GameObject *export_owner(const Scene &scene, const GameObject &member) {
  if (!member.blockout_peer) return &member;
  const Pair pair = resolve(scene, member);
  if (!pair.source) return &member;
  // An ordinary Inspector Active toggle may have enabled both. Prefer the artist's edits.
  if (!member.active_in_hierarchy() || (&member == pair.source && pair.mesh->active_in_hierarchy())) return nullptr;
  return pair.source;
}

}  // namespace bl::blockout_pair
