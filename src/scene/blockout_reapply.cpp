// SPDX-License-Identifier: GPL-2.0-or-later
#include "blockout_reapply.h"

#include "blockout_protection.h"
#include "blockout_pair.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <iterator>
#include <map>
#include <set>
#include <tuple>

namespace bl::blockout_reapply {
namespace {

using Pair = blockout_pair::Pair;
using Faces = blockout::Faces;

bool valid(const Mesh &m) {
  if (m.face_offsets.size() < 2 || m.face_offsets.front() != 0 ||
      m.face_offsets.back() != m.corner_verts.size()) return false;
  for (Vec3 p : m.positions)
    if (!finite_bits(p.x) || !finite_bits(p.y) || !finite_bits(p.z)) return false;
  for (uint32_t v : m.corner_verts)
    if (v >= m.vert_count()) return false;
  for (size_t f = 0; f < m.face_count(); ++f) {
    const size_t start = m.face_offsets[f], end = m.face_offsets[f + 1];
    if (end > m.corner_verts.size() || end < start + 3) return false;
    Vec3 n = m.face_normal(f);
    if (!finite_bits(n.x) || !finite_bits(n.y) || !finite_bits(n.z) || !(dot(n, n) > 0.5f)) return false;
  }
  return true;
}

bool current(const Pair &pair) {
  return pair.source && blockout_pair::complete_surface(*pair.source) && pair.source->mesh_renderer() &&
         pair.mesh->mesh_renderer() && pair.mesh->mesh_filter()->mesh && valid(*pair.source->mesh_filter()->mesh);
}

using Slots = std::vector<MaterialPtr>;

template<class T> bool identical_values(const std::vector<T> &a, const std::vector<T> &b) {
  return a.size() == b.size() && (a.empty() || std::memcmp(a.data(), b.data(), a.size() * sizeof(T)) == 0);
}

// A scene saves the editable cage, not the transient conversion session. Extra
// artist layers and changes to the original corner order still need review.
bool unchanged_conversion(const Mesh &a, const Mesh &b) {
  auto plain = [](const Mesh &m) {
    return m.vertex_groups.empty() && m.shape_keys.empty() && m.color_attributes.empty() &&
           m.edit_basis.empty() && m.edit_shape.empty() && m.sculpt_mask.empty();
  };
  return plain(a) && plain(b) && a.smooth == b.smooth && a.smooth_angle == b.smooth_angle &&
         a.seams_sharp == b.seams_sharp && a.face_offsets == b.face_offsets && a.corner_verts == b.corner_verts &&
         a.face_material == b.face_material && a.face_smooth == b.face_smooth && a.face_group == b.face_group &&
         a.seams == b.seams && a.sharp_edges == b.sharp_edges && a.loose_edges == b.loose_edges &&
         identical_values(a.positions, b.positions) && identical_values(a.uvs, b.uvs) &&
         identical_values(a.custom_normals, b.custom_normals);
}

Slots source_slots(const Pair &pair) {
  Slots slots = pair.source->mesh_renderer()->materials;
  if (slots.empty()) slots.emplace_back();  // implicit default material
  return slots;
}

bool same_material(const MaterialPtr &a, const MaterialPtr &b) {
  return a == b || (a && b && !a->asset_path.empty() && a->asset_path == b->asset_path);
}

// Resolve everything on private copies. A new source material must never
// inherit an unrelated override merely because the kernel reused its index.
bool remap(Mesh &mesh, const Slots &source, const Slots &original, const std::vector<int32_t> &old_index,
           Slots &artist, std::vector<int32_t> &index) {
  if (old_index.size() != original.size()) return false;
  if (artist.empty() && !original.empty()) artist.emplace_back();
  // Keep new assignments independent even when an override uses the same paint.
  std::set<int32_t> reserved(old_index.begin(), old_index.end());
  for (const auto &slot : source) {
    int32_t target = -1;
    for (size_t i = 0; i < original.size(); ++i) {
      if (!same_material(original[i], slot)) continue;
      if (target >= 0 || (size_t)old_index[i] >= artist.size()) return false;
      target = old_index[i];
    }
    if (target < 0) {
      target = 0;
      while ((size_t)target < artist.size() && (reserved.count(target) || artist[target] != slot)) ++target;
      if ((size_t)target == artist.size()) artist.push_back(slot);
      reserved.insert(target);
    }
    index.push_back(target);
  }
  if (mesh.face_material.empty()) mesh.face_material.resize(mesh.face_count(), 0);
  if (mesh.face_material.size() != mesh.face_count()) return false;
  for (int32_t &slot : mesh.face_material) {
    if (slot < 0 || (size_t)slot >= index.size()) return false;
    slot = index[slot];
  }
  return true;
}

// A resize preserves the order of parallel planes. Identify each corner by its
// three plane ranks, independent of vertex, face and starting corner numbering.
using Corner = std::array<size_t, 3>;
using Face = std::tuple<uint64_t, uint32_t, std::vector<Corner>>;
struct Surface {
  std::array<std::map<float, size_t>, 3> planes;
  std::set<Face> loops;
  std::set<std::vector<Corner>> shapes;

  bool read(const Mesh &m, const Faces &faces) {
    const size_t count = m.face_count();
    if (faces.piece.size() != count || faces.side.size() != count || faces.flat.size() != count) return false;
    for (Vec3 p : m.positions)
      for (int a = 0; a < 3; ++a) planes[a].emplace(p[a], 0);
    for (auto &axis : planes) {
      size_t rank = 0;
      for (auto &plane : axis) plane.second = rank++;
    }
    std::vector<Corner> corners;
    std::set<Corner> unique;
    for (Vec3 p : m.positions) {
      Corner c{};
      for (int a = 0; a < 3; ++a) c[a] = planes[a].at(p[a]);
      if (!unique.insert(c).second) return false;
      corners.push_back(c);
    }
    for (size_t f = 0; f < count; ++f) {
      if (!faces.piece[f] || !faces.flat[f] || faces.side[f] == blockout::kSideBlend || faces.side[f] == blockout::kSideInner) return false;
      std::vector<Corner> loop;
      for (size_t i = m.face_offsets[f]; i < m.face_offsets[f + 1]; ++i)
        loop.push_back(corners[m.corner_verts[i]]);
      std::rotate(loop.begin(), std::min_element(loop.begin(), loop.end()), loop.end());
      if (!shapes.insert(loop).second) return false;
      if (!loops.emplace(faces.piece[f], faces.side[f], std::move(loop)).second) return false;
    }
    return true;
  }
};

// A paired object can have had its entire mesh replaced. Require an intact
// artist face on every plane that will move, even if the source pair matches.
bool anchored(const Surface &base, const Surface &next, const Mesh &artist) {
  std::set<std::pair<int, size_t>> needed;
  for (int a = 0; a < 3; ++a) {
    if (base.planes[a].size() != next.planes[a].size()) return false;
    auto target = next.planes[a].begin();
    for (auto plane : base.planes[a]) {
      if (plane.first != target->first) needed.emplace(a, plane.second);
      ++target;
    }
  }
  std::vector<Corner> ranks(artist.vert_count());
  std::vector<uint8_t> known(artist.vert_count(), 1);
  for (size_t i = 0; i < artist.vert_count(); ++i) {
    for (int a = 0; a < 3; ++a) {
      auto plane = base.planes[a].find(artist.positions[i][a]);
      if (plane == base.planes[a].end()) known[i] = 0;
      else ranks[i][a] = plane->second;
    }
  }
  bool found = false;
  for (size_t f = 0; f < artist.face_count(); ++f) {
    std::vector<Corner> loop;
    for (size_t i = artist.face_offsets[f]; i < artist.face_offsets[f + 1]; ++i) {
      uint32_t v = artist.corner_verts[i];
      if (!known[v]) break;
      loop.push_back(ranks[v]);
    }
    if (loop.size() != artist.face_size(f)) continue;
    std::rotate(loop.begin(), std::min_element(loop.begin(), loop.end()), loop.end());
    if (!base.shapes.count(loop)) continue;
    found = true;
    for (const auto &c : loop)
      for (int a = 0; a < 3; ++a) needed.erase({a, c[a]});
  }
  return found && needed.empty();
}

// Only carry a new bevel point between planes that moved together. A point
// inside a stretched interval has no unique offset from either end.
bool transfer(const Surface &before, const Surface &after, Mesh &copy, int a) {
  const auto &old = before.planes[a], &now = after.planes[a];
  if (old.size() != now.size()) return false;
  std::vector<float> target;
  for (const auto &plane : now) target.push_back(plane.first);
  if (std::equal(old.begin(), old.end(), now.begin())) return true;
  for (Vec3 &p : copy.positions) {
    auto hi = old.lower_bound(p[a]);
    if (hi != old.end() && hi->first == p[a]) {
      p[a] = target[hi->second];
      continue;
    }
    if (hi == old.begin() || hi == old.end()) return false;
    const auto lo = std::prev(hi);
    const float shift = target[lo->second] - lo->first;
    if (shift != target[hi->second] - hi->first) return false;
    p[a] += shift;
    if (!(target[lo->second] < p[a] && p[a] < target[hi->second])) return false;
  }
  return true;
}

const char *replay(const Mesh &base, const Faces &origins, const Mesh &next, const Faces &faces,
                   const Mesh &artist, MeshPtr &result) {
  // Landing runs on the editor thread. Leave dense field meshes for explicit review.
  if (base.vert_count() > 16384 || next.vert_count() > 16384 || artist.vert_count() > 32768 ||
      base.corner_verts.size() > 16384 || next.corner_verts.size() > 16384 || artist.corner_verts.size() > 32768)
    return "This mesh exceeds the interactive face matching limit.";
  Surface before, after;
  if (!before.read(base, origins) || !after.read(next, faces) || before.loops != after.loops)
    return "A surface changed or has no unique piece, side and corner match.";
  if (!valid(artist)) return "The edited mesh contains invalid geometry.";
  if (!anchored(before, after, artist)) return "The edited mesh no longer has matching faces on the moving planes.";
  result = mesh_copy_bare(artist);
  for (int a = 0; a < 3; ++a)
    if (!transfer(before, after, *result, a)) return "An edited point has no unambiguous offset after resizing.";
  if (!valid(*result)) return "The resize would collapse an edited face.";
  for (size_t f = 0; f < artist.face_count(); ++f)
    if (!(dot(artist.face_normal(f), result->face_normal(f)) > 0)) return "An edited face would turn over.";
  return nullptr;
}

}  // namespace

void Session::cancel() {
  preview_slots_.clear();
  artist_slots_.clear();
  pending_.reset();
  edited_.reset();
  reason_.clear();
}

bool Session::capture(const Scene &scene, const GameObject &member) {
  const Pair pair = blockout_pair::resolve(scene, member);
  if (!current(pair)) return false;
  source_ = pair.source->id;
  artist_ = pair.mesh->id;
  if (!baseline_) {
    original_slots_ = source_slots(pair);
    artist_index_.clear();
    for (size_t i = 0; i < original_slots_.size(); ++i) artist_index_.push_back((int32_t)i);
  }
  baseline_ = pair.source->mesh_filter()->mesh;
  base_version_ = baseline_->version;
  base_deform_ = baseline_->deform_version;
  origins_ = std::make_shared<Faces>(pair.source->get<Blockout>()->state.faces);
  cancel();
  return true;
}

Result Session::refresh(const Scene &scene, const GameObject &member) {
  cancel();
  const Pair pair = blockout_pair::resolve(scene, member);
  if (!current(pair)) return Result::Unavailable;
  const auto &state = pair.source->get<Blockout>()->state;
  const MeshPtr &next = pair.source->mesh_filter()->mesh;
  MeshPtr &artist = pair.mesh->mesh_filter()->mesh;
  if (!baseline_ && !source_ && !artist_ && unchanged_conversion(*next, *artist)) {
    const auto *policy = pair.mesh->get<seam::Protection>();
    if (!policy || (policy->mode != seam::Manual && seam::preserves(*artist, policy->locks)))
      return capture(scene, member) ? Result::Applied : Result::Unavailable;
  }
  MeshPtr copy;
  const char *problem = "The original converted surface is unavailable.";
  if (baseline_ && baseline_->version == base_version_ && baseline_->deform_version == base_deform_ &&
      source_ == pair.source->id && artist_ == pair.mesh->id)
    problem = replay(*baseline_, *origins_, *next, state.faces, *artist, copy);
  if (!problem) {
    if (auto *policy = pair.mesh->get<seam::Protection>()) {
      if (policy->mode == seam::Manual) problem = "Manual sync is waiting for approval.";
      else if (!seam::preserves(*copy, policy->locks)) problem = "A locked boundary would change.";
    }
  }
  if (!problem) {
    copy->touch();
    artist = std::move(copy);
    capture(scene, member);
    return Result::Applied;
  }

  if (source_ != pair.source->id || artist_ != pair.mesh->id) {
    baseline_.reset();
    original_slots_.clear();
    artist_index_.clear();
    origins_.reset();
  }
  source_ = pair.source->id;
  artist_ = pair.mesh->id;
  preview_slots_ = source_slots(pair);
  artist_slots_ = pair.mesh->mesh_renderer()->materials;
  pending_ = next;
  pending_version_ = next->version;
  pending_deform_ = next->deform_version;
  hash_ = state.hash;
  edited_ = artist;
  version_ = artist->version;
  deform_ = artist->deform_version;
  reason_ = std::string(problem) + " Rebuild replaces the edited mesh. Cancel keeps your edits.";
  return Result::Conflict;
}

bool Session::approve(const Scene &scene, const GameObject &member) {
  if (!pending_) return false;
  const Pair pair = blockout_pair::resolve(scene, member);
  if (!current(pair) || pair.source->id != source_ || pair.mesh->id != artist_ ||
      source_slots(pair) != preview_slots_ || pair.mesh->mesh_renderer()->materials != artist_slots_ ||
      pair.source->mesh_filter()->mesh != pending_ || pending_->version != pending_version_ ||
      pending_->deform_version != pending_deform_ || pair.source->get<Blockout>()->state.hash != hash_ ||
      pair.mesh->mesh_filter()->mesh != edited_ || edited_->version != version_ || edited_->deform_version != deform_) {
    cancel();
    return false;
  }
  auto copy = mesh_copy_bare(*pending_);
  Slots slots = artist_slots_;
  std::vector<int32_t> index;
  if (!remap(*copy, preview_slots_, original_slots_, artist_index_, slots, index)) {
    reason_ = "The replacement material slots cannot be matched. Keep the edited mesh and check the materials.";
    return false;
  }
  copy->touch();
  pair.mesh->mesh_renderer()->materials = std::move(slots);
  pair.mesh->mesh_filter()->mesh = std::move(copy);
  Slots accepted = std::move(preview_slots_);
  if (!capture(scene, member)) return false;
  original_slots_ = std::move(accepted);
  artist_index_ = std::move(index);
  return true;
}

}  // namespace bl::blockout_reapply

namespace bl::seam {
namespace {

// Rebase independent edits only where topology and corner identity survived.
// A bevel with newly numbered corners needs explicit review.
bool reconcile(const Mesh &base, const Mesh &edited, const Mesh &next, MeshPtr &out) {
  auto matches = [&](const Mesh &m) {
    return base.face_offsets == m.face_offsets && base.corner_verts == m.corner_verts &&
           base.positions.size() == m.positions.size() && base.uvs.size() == m.uvs.size() &&
           base.face_material.size() == m.face_material.size();
  };
  if (!matches(edited) || !matches(next)) return false;
  auto copy = mesh_copy_bare(edited);
  auto merge = [](const auto &was, const auto &now, auto &artist, auto key) {
    for (size_t i = 0; i < was.size(); ++i) {
      if (key(was[i]) == key(now[i])) continue;
      if (key(was[i]) != key(artist[i]) && key(artist[i]) != key(now[i])) return false;
      artist[i] = now[i];
    }
    return true;
  };
  if (!merge(base.positions, next.positions, copy->positions, position) ||
      !merge(base.uvs, next.uvs, copy->uvs, [](Vec2 v) { return position(Vec3(v.x,v.y,0)); }) ||
      !merge(base.face_material, next.face_material, copy->face_material, [](int32_t i) { return i; })) return false;
  copy->touch();
  for (size_t f = 0; f < copy->face_count(); ++f)
    if (!(dot(copy->face_normal(f), next.face_normal(f)) > 0)) return false;
  out = std::move(copy);
  return true;
}

}  // namespace

static uint64_t neighbor_hash(const GameObject &group) {
  const auto *owner = blockout_of_piece(group);
  if (!owner) return 0;
  std::vector<blockout::Piece> pieces;
  blockout::Settings settings;
  BlockoutSnapshotNotes notes;
  blockout_snapshot(*owner,pieces,settings,&notes);
  return blockout_snapshot_hash(pieces,settings,&notes);
}

bool stage_partition(GameObject &group, GameObject &peer, MeshPtr &candidate,
                     const blockout::Faces &, bool initial, std::string &error) {
  if (!candidate || !readable(*candidate)) {
    error = "The proposed surface is incomplete.";
    return false;
  }
  auto &p = settings(peer);
  auto &review = p.review.p;
  const MeshPtr artist = peer.mesh_filter() ? peer.mesh_filter()->mesh : MeshPtr{};
  const auto generated = candidate;
  std::string reason;
  if (artist && (!initial || p.baseline)) {
    if (!readable(*artist)) {
      error = "The current editable surface is invalid.";
      return false;
    }
    const auto now = fingerprint(*artist);
    const auto incoming = fingerprint(*generated);
    const bool known = p.baseline && readable(*p.baseline);
    const auto before = known ? fingerprint(*p.baseline) : 0;
    if (known && before == incoming) candidate = artist;
    else if (now != incoming) {
      if (!known || (now != before && !reconcile(*p.baseline, *artist, *generated, candidate)))
        reason = "The rebuild would replace manual geometry edits.";
      else if (!preserves(*candidate, p.locks)) reason = "The rebuild changes a locked boundary.";
      else if (p.mode == Manual) reason = "Manual sync is waiting for a refresh.";
      else if (p.mode == Smart && before != now) {
        std::set<uint64_t> original, surviving;
        for (size_t f = 0; f < p.baseline->face_count(); ++f) original.insert(face(*p.baseline,f));
        for (size_t f = 0; f < candidate->face_count(); ++f) surviving.insert(face(*candidate,f));
        for (size_t f = 0; f < artist->face_count(); ++f) {
          const auto k = face(*artist,f);
          if (!original.count(k) && !surviving.count(k)) {
            reason = "An edited face meets the changed boundary.";
            break;
          }
        }
      }
    }
    if (!reason.empty() && review && review->approved && review->original == artist &&
        review->fingerprint == now && review->owner_hash == neighbor_hash(group) && review->generated && fingerprint(*review->generated) == incoming &&
        review->proposal && fingerprint(*review->proposal) == fingerprint(*candidate)) return true;
  }
  review = std::make_shared<Review>();
  review->generated = generated;
  if (reason.empty()) return true;
  review->proposal = candidate;
  review->original = artist;
  review->fingerprint = fingerprint(*artist);
  review->owner_hash = neighbor_hash(group);
  review->reason = reason;
  error = peer.name + ": " + reason + " Select the mesh to review.";
  return false;
}

// The first linked mesh holds one rollback snapshot for the whole build.
// Keep only piece parameters and local transforms. A deleted or reparented
// piece makes this snapshot unsafe, and must never be silently recreated.
static Protection *coordinator(GameObject &owner) {
  for (auto *child : owner.children)
    if (child->blockout_peer && child->active && child->get<Protection>()) return child->get<Protection>();
  return nullptr;
}

static std::map<uint64_t,GameObject *> members(GameObject &owner) {
  std::map<uint64_t,GameObject *> pieces;
  auto pending = owner.children;
  while (!pending.empty()) {
    auto *child = pending.back();
    pending.pop_back();
    if (child->get<Blockout>()) continue;
    if (child->get<BlockoutPiece>()) pieces.emplace(child->id, child);
    pending.insert(pending.end(), child->children.begin(), child->children.end());
  }
  return pieces;
}

static std::string snapshot(GameObject &owner) {
  Scene scene;
  for (auto [id, piece] : members(owner)) {
    scene.reserve_owner_floor(id);
    auto *copy = scene.create(std::to_string(piece->parent->id));
    if (copy->id != id) return {};
    copy->set_local(piece->local());
    copy->active = piece->active;
    copy->add_component(piece->get<BlockoutPiece>()->clone());
  }
  return save_scene_text(scene);
}

bool cancel_partition(GameObject &owner) {
  const auto *p = coordinator(owner);
  if (!p || p->approved_pieces.empty()) return false;
  Scene saved;
  std::string error;
  if (!load_scene_text(p->approved_pieces,saved,error)) return false;
  auto pieces = members(owner);
  size_t count = 0;
  saved.for_each([&](GameObject &) { ++count; });
  if (count != pieces.size()) return false;
  for (auto [id,piece] : pieces) {
    const auto *old = saved.find(id);
    if (!old || !old->get<BlockoutPiece>() || old->name != std::to_string(piece->parent->id)) return false;
  }
  for (auto [id,piece] : pieces) {
    auto *old = saved.find(id);
    auto *dst = piece->get<BlockoutPiece>();
    *dst = *old->get<BlockoutPiece>();
    dst->owner = piece;
    piece->active = old->active;
    piece->set_local(old->local());
  }
  for (auto *child : owner.children)
    if (auto *policy = child->get<Protection>()) policy->review.p.reset();
  owner.get<Blockout>()->state.hash_valid = false;
  return true;
}

void accept_partition(GameObject &peer, const MeshPtr &candidate) {
  auto &p = settings(peer);
  p.baseline = p.review.p && p.review.p->generated ? p.review.p->generated : candidate;
  p.review.p.reset();
  if (peer.parent && peer.parent->get<Blockout>() && coordinator(*peer.parent) == &p)
    p.approved_pieces = snapshot(*peer.parent);
}

}  // namespace bl::seam
