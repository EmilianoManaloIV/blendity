// SPDX-License-Identifier: GPL-2.0-or-later
// The VRChat world kit in the editor (round 362, task 0339): colliders fitted and drawn, and Generate Lighting's Fix
// that marks the still meshes Contribute GI - the shapes are scene/colliders'.
#include "editor.h"
#include "ac123/inspector.h"
#include "ac123/overlay.h"

#include "../scene/colliders.h"
#include "../scene/lod.h"
#include "../scene/export.h"
#include "../scene/ac123/export.h"
#include "../scene/ac123/save.h"
#include "../scene/ac123/api.h"
#include "../scene/blockout_object.h"
#include "../core/core.h"
#include "../image/image.h"
#include <cstring>

namespace bl {

/* An LOD Group's mesh for the Game view: its height on screen (its bounds' height over the distance, by the focal term)
 * picks the level; nullptr when the group culls it. Every other view, and an object without a group, draws `m`. */
const Mesh *Editor::lod_for_view(const GameObject &g, const Mesh &m) {
  const LODGroupComponent *lg = g.get<LODGroupComponent>();
  if (!lg || !lg->enabled || !lod_view_.on || lod_deforms(g)) return &m;
  const AABB b = render_bounds(m).transformed(g.world_matrix());  // (the mesh this view draws - review 363: not another evaluation)
  const float height = b.valid() ? std::max(b.max.y - b.min.y, std::max(b.max.x - b.min.x, b.max.z - b.min.z)) : 0.0f;
  const float dist = std::max(1e-3f, length(b.center() - lod_view_.eye));
  const float screen = height * lod_view_.half_focal / (lod_view_.ortho ? 1.0f : dist);
  const int level = lod_level(*lg, screen);
  return level < 0 ? nullptr : lod_mesh(*lg, m, level);
}

/* Fit to Mesh ticked (or a collider just added): the collider sized to its mesh, the tick cleared - part of the step
 * that ticked it, never a step of its own (a loaded or undone state asking for it is fitted quietly). */
void Editor::update_collider_fits() {
  if (!walk_due(collider_walk_)) {  // (round 436, ADR 0115: 7 ms a frame at 50,000 objects, for a tick set once)
    walks_skipped_++;
    return;
  }
  WalkScope scope{*this, collider_walk_};
  bool any = false;
  scene_->for_each([&](GameObject &g) {
    ColliderComponent *c = g.get<ColliderComponent>();
    if (!c || !c->fit) return;
    const Mesh *m = g.evaluated_mesh();
    if (g.evaluation_pending(0) || !collider_source_current(g)) return;
    c->fit = false;
    if (!m || !m->bounds().valid()) return;
    fit_collider(*c, *m);
    auto_colliders_.primitive_fitted(g);
    any = true;
  });
  if (any) scene_dirty_ = true;
}

/* A collider's wire mesh, kept while its fields and its mesh stay the same (review 362: one made a frame each). */
const Mesh *Editor::collider_wire(const GameObject &g, const ColliderComponent &c) {
  static const Mesh kEmpty;
  const Mesh *m = g.evaluated_mesh();
  const Mesh &src = m ? *m : kEmpty;  // (an empty's Box, Sphere or Capsule: an invisible wall)
  uint64_t key = (uint64_t)c.shape * 1000003ull + src.version;
  /* The fields' bits, not (uint64_t)(f * 10000): that conversion is undefined for a negative centre (a door leaf's
   * collider, round 515), a NaN or a huge size, and UBSan stops on it; the bits are exact and defined for every float. */
  for (float f : {c.center.x, c.center.y, c.center.z, c.size.x, c.size.y, c.size.z, c.radius, c.height}) {
    uint32_t bits = 0;
    std::memcpy(&bits, &f, sizeof bits);
    key = key * 31 + bits;
  }
  ColliderWire &w = collider_wires_[g.id];
  if (w.mesh && w.key == key) return w.mesh.get();
  w = {key, collider_mesh(c, src)};
  return w.mesh.get();
}

bool Editor::set_collision_enabled(uint64_t owner, bool enabled) {
  if (playing_ || edit_mode_) return false;
  auto *g = scene_->find(owner);
  if (!g) return false;
  Component *collider = g->get<ColliderComponent>();
  if (!collider) collider = g->get<CompoundColliderComponent>();
  if (!collider || collider->enabled == enabled) return false;
  collider->enabled = enabled;
  mark_changed("Toggle Collision");
  return true;
}

namespace {
struct CollisionChoices {
  CompoundColliderComponent *set, *volume = nullptr;
  ColliderComponent *single;
  bool advanced, mesh, solids = false, triggers = false, bounds = false, hull = false;
  int solid_count = 0, trigger_count = 0;

  explicit CollisionChoices(GameObject &g) : set(g.get<CompoundColliderComponent>()), single(g.get<ColliderComponent>()) {
    advanced = set && set->data.compare(0, 4, "cc2 ") == 0;
    mesh = single && single->shape == int(ColliderShape::Mesh);
    if (advanced) {
      ac123::Compound stored;
      if (ac123::decode_compound(set->data, g.id, stored)) {
        for (const auto &part : stored.parts) {
          if (part.trigger) ++trigger_count;
          else {
            ++solid_count;
            hull |= part.shape == ac123::Shape::Hull;
          }
        }
      }
    }
    for (auto *child : g.children) {
      auto *cc = child->get<CompoundColliderComponent>();
      if (cc && cc->managed_trigger) {
        volume = cc;
        break;
      }
    }
    solids = single ? single->enabled && !mesh : set && set->enabled && (!advanced || (solid_count && set->solids_enabled));
    bounds = volume && volume->enabled && volume->triggers_enabled;
    triggers = !single && trigger_count && set->enabled && set->triggers_enabled;
  }
};
}  // namespace

// Authoring action only. Jolt builds a tree for triangle meshes, so the
// triangle count is a proxy for cost, not the number tested at every contact.
bool Editor::auto_fit_collision(uint64_t owner, std::string &result) {
  auto *g = scene_->find(owner);
  result = "Choose a finished mesh outside Play or Edit Mode.";
  if (!g || playing_ || edit_mode_ || blockout_uses_as_piece(*g) || !g->active_in_hierarchy() ||
      auto_colliders_.busy() || auto_colliders_.pending(owner) || !collider_source_current(*g)) return false;
  const auto *m = g->evaluated_mesh();
  if (!m || g->evaluation_pending(0) || m->face_offsets.size() < 2 || m->face_offsets.front() ||
      m->face_offsets.back() != m->corner_verts.size()) return false;
  const auto *rb = g->get<Rigidbody>();
  const auto *saved = g->get<CompoundColliderComponent>();
  result = "Kept single, disabled or advanced collision.";
  if (g->get<ColliderComponent>() || (saved && (!saved->enabled || saved->managed_trigger ||
      saved->data.compare(0, 4, "cc1 ") != 0))) return false;
  result = "Use a primitive or Moving Objects for a Rigidbody.";
  if (rb && rb->enabled) return false;
  if (saved) {
    std::vector<ColliderPart> current;
    result = "Kept manual or stale parts. Review the fit first.";
    if (!compound_parts(*g, current) || std::any_of(current.begin(), current.end(),
        [](const ColliderPart &p) { return p.manual; })) return false;
  }

  result = "Repair invalid or collapsed geometry first.";
  const auto model = g->world_matrix();
  for (const auto &p : m->positions) {
    const Vec3 q = model.point(p);
    if (!finite_bits(q.x) || !finite_bits(q.y) || !finite_bits(q.z)) return false;
  }
  for (auto v : m->corner_verts) if (v >= m->positions.size()) return false;
  size_t triangles = 0;
  std::vector<uint32_t> local;
  for (size_t f = 0; f < m->face_count(); ++f) {
    const auto start = m->face_offsets[f], end = m->face_offsets[f + 1];
    if (end > m->corner_verts.size() || end < start || end - start < 3) return false;
    meshops::triangulate_face_local(*m, f, local);
    const auto *idx = m->face_verts(f);
    for (size_t i = 0; i + 2 < local.size(); i += 3) {
      const Vec3 a = model.point(m->positions[idx[local[i]]]);
      const Vec3 b = model.point(m->positions[idx[local[i+1]]]);
      const Vec3 c = model.point(m->positions[idx[local[i+2]]]);
      if (length(cross(b-a, c-a)) > 0) ++triangles;
    }
  }
  if (!triangles) return false;
  ColliderFit fit;
  std::string reason;
  const bool fitted = preview_compound(*g, compound_limit_, 0, fit, reason);
  const size_t count = fit.parts.size();
  // Connected solids share faces. Exact stair treads often replace only
  // eight exposed triangles. Charge per child without a size threshold.
  constexpr size_t triangles_per_shape = 8;
  const bool simple = fitted && !fit.sampled && count &&
                      (count == 1 || count <= triangles / triangles_per_shape);
  if (simple) {
    if (!apply_compound(*g, fit, result)) return false;
    mark_changed("Auto Fit Colliders");
    result = strprintf("Auto chose %zu shape%s for %zu triangles.", count, count == 1 ? "" : "s", triangles);
  } else {
    // Keep a successful candidate disabled so Primitive can restore it in
    // one click. Never replace an existing saved set with a failed fit.
    if (fitted && !saved && !apply_compound(*g, fit, result)) return false;
    if (!set_collision_type(owner, CollisionType::Mesh, true, result)) return false;
    result = strprintf("Auto chose Mesh (%zu triangles). ", triangles);
    if (!fitted) result += "No simple fit. " + reason;
    else if (fit.sampled) result += "Simple fit was approximate.";
    else result += strprintf("%zu shapes cost more by estimate.", count);
  }
  return true;
}

bool Editor::set_collision_type(uint64_t owner, CollisionType type, bool enabled, std::string &error) {
  error = "Choose a mesh outside Play and Edit Mode.";
  auto *g = scene_->find(owner);
  if (playing_ || edit_mode_ || !g) return false;
  CollisionChoices c(*g);
  auto *single = c.single;
  auto *saved = c.set;
  const bool moving = g->get<Rigidbody>() && g->get<Rigidbody>()->enabled;
  const auto *mesh = g->evaluated_mesh();
  error = "Wait for the mesh to finish rebuilding.";
  if (enabled && (!mesh || !mesh->face_count() || g->evaluation_pending(0) || !collider_source_current(*g))) return false;
  error.clear();
  if (saved && saved->managed_trigger && type != CollisionType::Trigger) {
    error = "Select the parent object to change solid collision.";
    return false;
  }
  if (type == CollisionType::Trigger || type == CollisionType::Bounds) {
    const bool bounds = type == CollisionType::Bounds || !c.trigger_count;
    if ((bounds ? c.bounds : c.triggers) == enabled) return false;
    if (moving && enabled) {
      error = "Use a separate static object for overlap volumes.";
      return false;
    }
    if (bounds && c.volume) {
      c.volume->enabled = enabled;
      if (enabled) c.volume->triggers_enabled = true;
    } else if (!bounds) {
      if (single && c.mesh && single->prior_shape == -2 && !single->enabled) {
        g->remove_component(single);
        single = nullptr;
      }
      if (single) {
        error = "Turn off Mesh or remove the single Collider to restore triggers.";
        return false;
      }
      if (!saved->enabled && enabled) saved->solids_enabled = false;
      saved->triggers_enabled = enabled || !c.solids;
      saved->enabled = enabled || c.solids;
    } else {
      // A separate static sensor shares the owner's pose. Its own cube keeps
      // the saved source stable across solid mode changes and manual resizing.
      if (saved && saved->managed_trigger) {
        error = "Select the parent object to add a trigger box.";
        return false;
      }
      const auto b = mesh->bounds();
      const auto size = b.max - b.min;
      auto cube = primitives::cube();
      for (auto &v : cube->positions) v = v * size;
      ac123::FitInput input;
      input.positions = cube->positions;
      input.face_offsets = cube->face_offsets;
      input.corner_verts = cube->corner_verts;
      ac123::Compound set;
      set.owner = owner;  // The wire format binds to the child id on decode.
      set.source = ac123::geometry_source(input);
      ac123::Part box;
      box.id = set.high_water = 1;
      box.size = size;
      box.trigger = box.manual = true;
      ac123::Part world;
      set.parts.push_back(box);
      std::string data;
      if (!b.valid() || !ac123::world_part(g->world_matrix(), box, world) || !ac123::encode_compound(set, data)) {
        error = "Use a solid mesh with nonzero thickness and no shear.";
        return false;
      }
      auto *child = scene_->create("Trigger Box", g);
      child->set_local_position(b.center());
      child->add<MeshFilter>()->mesh = std::move(cube);
      auto *cc = child->add<CompoundColliderComponent>();
      cc->managed_trigger = true;
      cc->data = std::move(data);
    }
  } else if (type == CollisionType::Mesh) {
    if (enabled == (c.mesh && single->enabled)) return false;
    if (enabled && (moving || (c.trigger_count && c.triggers))) {
      error = moving ? "Mesh collision requires a static object." : "Turn off the compound's triggers before switching to Mesh.";
      return false;
    }
    if (!single) {
      single = g->add<ColliderComponent>();
      single->prior_shape = saved ? -2 : -1;
    } else if (!c.mesh) single->prior_shape = single->shape;
    if (saved) saved->enabled = false;
    single->shape = int(ColliderShape::Mesh);
    single->fit = false;
    single->enabled = enabled;
  } else {
    if (c.solids == enabled) return false;
    if (c.mesh && saved && single->prior_shape == -2) {
      if (c.advanced && !c.solid_count) {
        error = "This saved set has no solid parts.";
        return false;
      }
      g->remove_component(single);
      single = nullptr;
    }
    if (single) {
      if (c.mesh) {
        const int prior = single->prior_shape;
        single->shape = prior >= 0 && prior <= 3 ? prior : 0;
        single->prior_shape = -1;
        if (prior < 0 || prior > 3) fit_collider(*single, *mesh);
      }
      single->enabled = enabled;
    } else if (saved) {
      if (c.advanced) {
        if (!c.solid_count) {
          error = "This set contains no solid parts. Add solids in Advanced Preview.";
          return false;
        }
        if (!saved->enabled && enabled) saved->triggers_enabled = false;
        saved->solids_enabled = enabled || !c.triggers;
        saved->enabled = enabled || (c.trigger_count && c.triggers);
      } else saved->enabled = enabled;
    } else if (moving) {
      auto *box = g->add<ColliderComponent>();
      fit_collider(*box, *mesh);
      box->fit = false;
    } else {
      ColliderFit fit;
      if (!preview_compound(*g, compound_limit_, compound_padding_, fit, error) ||
          !apply_compound(*g, fit, error)) return false;
    }
  }
  mark_changed("Change Collider Type");
  return true;
}

// ADR 0196. Preview is editor state only. The component is written once on Apply.
void Editor::draw_compound_tools(GameObject &g, ui::Layout &lay) {
  auto &u = ui_;
  auto &fit = compound_preview_;
  // The wires are baked into Scene pictures and can also be reused as recorded overlays.
  auto invalidate_wires = [&] {
    overlay_keep_.valid = false;
    scene_cache_.key = 0;
    for (auto &entry : window_caches_) entry.second.scene.key = 0;
    u.redraw = true;
  };
  auto clear = [&] {
    // The Inspector may run after Scene. An unrelated edit must not discard that frame's picture.
    if (!fit.parts.empty()) invalidate_wires();
    if (compound_remove_ || !compound_status_.empty()) u.redraw = true;
    fit = {};
    compound_preview_visible_ = true;
    compound_remove_ = false;
    compound_index_ = 1;
    compound_status_.clear();
    compound_owner_ = g.id;
    compound_revision_ = notice_revision_;
  };
  if (compound_owner_ != g.id || compound_revision_ != notice_revision_) clear();
  auto *saved = g.get<CompoundColliderComponent>();
  auto *single = g.get<ColliderComponent>();
  auto &controller = auto_colliders();
  if (single && single->enabled && single->collision_timing == 2 && controller.collision_stale(g.id)) {
    u.label(lay.row(), "Collision is outdated.");
    if (u.button(lay.row(), "Regenerate") && !playing_ && !collaboration_view_only()) {
      single->fit = true;
      mark_changed("Regenerate primitive collider");
      return;
    }
  }
  if (fit.parts.empty() && !controller.pending(g.id) && !controller.busy()) {
    if (!single && (!saved || (saved->enabled && saved->data.compare(0, 4, "cc1 ") == 0))) {
      if (u.button(lay.row(), "Auto Fit Collision")) {
        std::string result;
        const bool changed = auto_fit_collision(g.id, result);
        if (changed) {
          invalidate_wires();
          clear();
        }
        toast(changed ? LogLevel::Info : LogLevel::Warning, result);
        return;
      }
      u.tooltip("Estimate simple shapes versus static triangles at zero padding and apply once. Undo or override below.");
    }
    const CollisionChoices modes(g);
    auto toggle = [&](const char *label, CollisionType type, bool value, const char *tip) {
      const bool clicked = u.toggle_row(lay.row(), label, value);
      u.tooltip(tip);
      if (!clicked) return false;
      std::string error;
      if (set_collision_type(g.id, type, value, error)) {
        invalidate_wires();
        clear();
      } else {
        compound_status_ = error;
        u.redraw = true;
      }
      return true;
    };
    const bool box_only = modes.mesh && single->prior_shape == -1;
    if (modes.trigger_count && toggle("Trigger Volumes", CollisionType::Trigger, modes.triggers,
                                     "Enable saved overlap volumes without changing solid parts.")) return;
    if ((!saved || !saved->managed_trigger) && (
        toggle("Trigger Box", CollisionType::Bounds, modes.bounds,
               "Add or toggle one nonblocking bounds box. Resize its Trigger Box child separately.") ||
        toggle(box_only ? "Box Collider" : modes.hull || (single && single->shape == 3) ? "Solid Shapes" : "Primitive Colliders",
               CollisionType::Primitive, modes.solids,
               box_only ? "Replace Mesh with one bounding box. This can block openings." :
                          "Fit simple shapes or restore saved solids. Replaces active Mesh collision.") ||
        toggle("Mesh Collider", CollisionType::Mesh, modes.mesh && single->enabled,
               "Static triangles. Use when simpler shapes miss features. Replaces active solid shapes."))) return;
    if (modes.mesh && single->enabled) {
      if (const auto *m = g.evaluated_mesh())
        u.label(lay.row(), strprintf("%zu mesh faces", m->face_count()));
    } else if (modes.advanced) {
      u.label(lay.row(), strprintf("%d solids, %d triggers enabled", modes.solids ? modes.solid_count : 0,
                                    (modes.triggers ? modes.trigger_count : 0) + int(modes.bounds)));
    }
    if ((single || (modes.advanced && !saved->enabled)) && !compound_status_.empty()) {
      u.label(lay.row(), compound_status_);
      u.tooltip(compound_status_);
    }
  }
  if (single || saved) {
    if (u.toggle_row(lay.row(), "Show Applied Colliders", show_applied_colliders_)) invalidate_wires();
    u.tooltip("Show or hide applied collision wires in the Scene view.");
    bool enabled = single ? single->enabled : saved->enabled;
    if (u.toggle_row(lay.row(), "Collision Enabled", enabled) && set_collision_enabled(g.id, enabled)) {
      invalidate_wires();
      clear();
      return;
    }
    u.tooltip("Toggle this component for Play. A separate Trigger Box child keeps its own switch.");
  }
  if (single) {
    u.label(lay.row(), single->prior_shape == -2 ? "Saved solids available to restore." : "Single Collider takes priority.");
    u.tooltip("For a compound fit, open the Collider header menu and choose Remove Component.");
    return;
  }
  auto field = [&](const char *label) {
    auto r = lay.row();
    int width = std::min(u.px(105), r.w / 2);
    u.label({r.x, r.y, width, r.h}, label);
    return Recti{r.x + width, r.y, r.w - width, r.h};
  };
  auto message = [&](const std::string &s) {
    for (auto line : u.wrap_lines(s, std::max(1, lay.area.w - lay.indent - u.px(8)))) {
      u.label(lay.row(), s.substr(line.first, line.second - line.first));
      u.tooltip(s);
    }
  };
  if (!saved && fit.parts.empty() && !controller.pending(g.id) && !controller.busy()) {
    message(CollisionChoices(g).bounds ? "Trigger only. No solid collision." : "No collider. A preview alone has no collision.");
    if (u.button(lay.row(), "Add Box Collider")) {
      g.add<ColliderComponent>();
      mark_changed("Add Box Collider");
      invalidate_wires();
      clear();
      return;
    }
    u.tooltip("Fit a single Box Collider to this mesh. For multiple shapes, generate and apply a preview instead.");
  }
  const auto *body = g.get<Rigidbody>();
  const bool moving_body = body && body->enabled;
  // Match Jolt dispatch even for a malformed record missing the separator.
  const bool advanced_saved = saved && saved->data.compare(0, 3, "cc2") == 0;
  if (fit.parts.empty() && (controller.options.advanced || advanced_saved)) {
    if (advanced_saved && saved->enabled) {
      message("Advanced compound saved. Check before Play.");
      if (u.button(lay.row(), "Check Applied Geometry")) {
        compound_status_ = ac123::checked_geometry_label(g);
        u.redraw = true;
      }
      if (!compound_status_.empty()) message(compound_status_);
    } else {
      std::vector<ColliderPart> active;
      if (saved) compound_parts(g, active);
      message(ac123::applied_label(saved != nullptr, (int)active.size()));
      if (saved && !saved->enabled) message("Collision disabled for Play.");
      else if (saved && active.empty() && !moving_body) message("Refit the compound before Play.");
    }
    if (controller.options.advanced) {
      u.push_id("advanced");
      const auto before = controller.overlay.mode;
      const bool visible = controller.overlay.visible;
      if (u.button(lay.row(), "Select Volumes")) vg124::open_editor(*this, vg124::EditorPage::Pick);
      ac123::draw_inspector(*this, u, lay, g.id, compound_index_);
      if (before != controller.overlay.mode || visible != controller.overlay.visible) invalidate_wires();
      u.pop_id();
      return;
    }
  }
  if (!advanced_saved && !compound_status_.empty()) message(compound_status_);
  if (fit.parts.empty()) {
    if (saved && !advanced_saved) {
      std::vector<ColliderPart> current;
      if (compound_parts(g, current))
        message(strprintf("%d collision parts saved", (int)current.size()));
      else if (!saved->enabled)
        message("Collision disabled for Play.");
      else if (moving_body)
        message("Legacy compounds require a static mesh.");
      else
        message("No active fit. Refit before Play.");
    }
    if (moving_body) message("For a Rigidbody, use Moving Objects in Advanced Preview.");
    else if (!advanced_saved) {
      int budget = compound_limit_ == kCompoundLimit ? 0 : compound_limit_;
      if (u.int_field(u.id("auto_limit"), field("Parts (0 auto)"), budget, 0, kCompoundLimit))
        compound_limit_ = budget ? budget : kCompoundLimit;
      u.tooltip("Zero uses as many parts as needed. Enter a positive budget to limit this fit.");
      u.float_field(u.id("auto_pad"), field("Padding"), compound_padding_, 0.005f, 0, 1);
      if (u.button(lay.row(), "Preview Colliders")) {
        clear();
        preview_compound(g, compound_limit_, compound_padding_, fit, compound_status_);
        if (!fit.parts.empty()) {
          compound_angles_ = fit.parts.front().rotation.to_euler();
          invalidate_wires();
        }
        u.redraw = true;  // also show a refusal
        return;
      }
      u.tooltip("Use closed shells on a static mesh. Red wires show the basic preview. Saved wires stay green.");
    }
    if (u.button(lay.row(), "Advanced Preview")) {
      clear();
      controller.options.advanced = true;
      if (controller.overlay.mode == ac123::OverlayMode::Off) controller.overlay.mode = ac123::OverlayMode::XRay;
      u.redraw = true;
      return;
    }
    u.tooltip("Choose a preset and avatar size. Edit materials, layers and triggers before applying.");
    if (saved) {
      if (!compound_remove_) {
        if (u.button(lay.row(), "Remove Compound...")) compound_remove_ = true;
        u.tooltip("Review removal of all fitted shapes and your manual adjustments.");
      } else {
        message("Remove all fitted and manual parts?");
        if (u.button(lay.row(), "Confirm Remove Compound")) {
          g.remove_component(saved);
          mark_changed("Remove Compound Colliders");
          invalidate_wires();
          clear();
          return;
        }
        u.tooltip("Remove every part from this object. Undo restores the set.");
        if (u.button(lay.row(), "Keep Compound")) clear();
        u.tooltip("Cancel removal and keep every collision shape.");
      }
    }
    return;
  }
  auto *mesh = g.evaluated_mesh();
  if (!mesh || mesh->uid.v != fit.mesh_uid || mesh->version != fit.mesh_version || g.evaluation_pending(0)) {
    clear();
    compound_status_ = "Mesh changed. Preview again.";
    return;
  }
  if (u.toggle_row(lay.row(), "Show Preview", compound_preview_visible_)) invalidate_wires();
  u.tooltip("Hide or show the pending shapes without applying or discarding them.");
  if (fit.sampled) message("Approximate fit. Check edges, thin walls and openings.");
  if (fit.padding > 0) message("Padding can close gaps. Check passages.");
  int covered = 0;
  const size_t stride = std::max<size_t>(1, (mesh->positions.size() + 511) / 512);
  int samples = 0;
  for (size_t i = 0; i < mesh->positions.size(); i += stride) {
    ++samples;
    for (const auto &p : fit.parts)
      if (collider_contains(p, mesh->positions[i])) {
        ++covered;
        break;
      }
  }
  const auto budget = fit.limit == kCompoundLimit ? std::string("Auto") : strprintf("%d limit", fit.limit);
  message(strprintf("%d shapes / %s. %d of %d sampled vertices uncovered.", (int)fit.parts.size(), budget.c_str(), samples - covered, samples));
  if (u.button(lay.row(), saved ? "Replace Compound" : "Apply Compound")) {
    if (apply_compound(g, fit, compound_status_)) {
      mark_changed("Apply Compound Colliders");
      clear();
    }
    return;
  }
  u.tooltip("Save the previewed collision shapes on this object in one Undo step.");
  if (u.button(lay.row(), "Cancel Preview")) return clear();
  u.tooltip("Discard this preview and keep the saved collision shapes.");
  const int old = compound_index_;
  u.int_field(u.id("auto_part"), field("Part"), compound_index_, 1, (int)fit.parts.size());
  compound_index_ = std::clamp(compound_index_, 1, (int)fit.parts.size());
  auto &p = fit.parts[(size_t)compound_index_ - 1];
  if (old != compound_index_) compound_angles_ = p.rotation.to_euler();
  u.push_id(p.id);
  const char *names[] = {"Box", "Sphere", "Capsule"};
  message(std::string(names[p.shape]) + (p.manual ? " (manual override)" : " (automatic)"));
  auto vector = [&](const char *label, Vec3 &value, float low, float high, float speed) {
    auto r = field(label);
    bool changed = false;
    for (int i = 0; i < 3; i++) {
      Recti cell{r.x + i * r.w / 3, r.y, r.w / 3 - u.px(2), r.h};
      changed |= u.float_field(u.id(std::string(label) + char('x' + i)), cell, value[i], speed, low, high);
    }
    return changed;
  };
  bool changed = vector("Center", p.center, -1e5f, 1e5f, 0.01f);
  if (vector("Angles (deg)", compound_angles_, -3600, 3600, 1.f)) {
    p.rotation = Quat::euler(compound_angles_);
    changed = true;
  }
  if (!p.shape)
    changed |= vector("Size", p.size, 0.002f, 1e5f, 0.01f);
  else {
    changed |= u.float_field(u.id("auto_radius"), field("Radius"), p.radius, 0.01f, 0.001f, 1e5f);
    if (p.shape == 2) changed |= u.float_field(u.id("auto_height"), field("Height"), p.height, 0.01f, 0.002f, 1e5f);
  }
  u.pop_id();
  if (changed) {
    compound_status_.clear();
    p.manual = true;
    invalidate_wires();
  }
}

/* Applied wires and the Basic preview can be visible at the same time. */
void Editor::draw_colliders() {
  const auto *focus = active_object();
  scene_->for_each([&](GameObject &g) {
    const auto &fit = compound_preview_;
    const bool preview = compound_preview_visible_ && g.id == fit.owner && !fit.parts.empty() &&
                         notice_revision_ == compound_revision_ && is_selected(g.id) && !playing_;
    const auto *c = show_applied_colliders_ ? g.get<ColliderComponent>() : nullptr;
    const auto *compound = show_applied_colliders_ && !c ? g.get<CompoundColliderComponent>() : nullptr;
    if ((!preview && (!c || !c->enabled) && (!compound || !compound->enabled)) || !g.active_in_hierarchy()) return;
    const bool inspecting = &g == focus;
    // Draw a faint silhouette behind the ordinary depth-tested edge. Keep
    // other rooms out of the foreground when inspecting a large scene.
    auto line = [&](Vec3 a, Vec3 b, uint32_t color, bool silhouette) {
      if (silhouette) scene_r3d_.line(a, b, Color::hex(color, 75), false);
      scene_r3d_.line(a, b, color, true, 3e-4f);
    };
    auto draw_parts = [&](const std::vector<ColliderPart> &parts, uint32_t color, bool silhouette) {
      for (const auto &p : parts) {
        auto pt = [&](Vec3 v) { return g.world_matrix().point(p.center + p.rotation.rotate(v)); };
        auto edge = [&](Vec3 a, Vec3 b) { line(pt(a), pt(b), color, silhouette); };
        if (!p.shape) {
          for (int i = 0; i < 8; i++) {
            auto corner = [&](int j) { return p.size * Vec3(j & 1 ? 0.5f : -0.5f, j & 2 ? 0.5f : -0.5f, j & 4 ? 0.5f : -0.5f); };
            for (int bit : {1, 2, 4})
              if (!(i & bit)) edge(corner(i), corner(i | bit));
          }
        } else {
          const float half = p.shape == 2 ? std::max(0.f, p.height * 0.5f - p.radius) : 0.f;
          for (int a = 0; a < 3; a++) {
            for (int sign : {-1, 1}) {
              if (a == 1 && !half && sign < 0) continue;
              auto arc = [&](int i) {
                const float t = kPi * i / 16;
                Vec3 v;
                v[a] = std::cos(t) * p.radius;
                if (a == 1) {
                  v = {std::cos(t) * p.radius, sign * half, std::sin(t) * p.radius};
                } else
                  v.y = sign * (half + std::sin(t) * p.radius);
                return v;
              };
              for (int i = 0; i < (a == 1 ? 32 : 16); i++) edge(arc(i), arc(i + 1));
              if (a != 1 && half) {
                Vec3 v;
                v[a] = sign * p.radius;
                edge(v + Vec3(0, half, 0), v - Vec3(0, half, 0));
              }
            }
          }
        }
      }
    };
    const bool advanced = compound && compound->data.compare(0, 3, "cc2") == 0;
    const bool inspect_compound = inspecting || (compound && compound->managed_trigger && focus && g.parent == focus);
    if (compound && compound->enabled && advanced && inspect_compound) {
      ac123::Compound set;
      if (ac123::installed_compound(g, set))
        ac123::draw_saved_wires(scene_r3d_, g.world_matrix(), set);
    }
    if (compound && compound->enabled && !advanced) {
      std::vector<ColliderPart> parts;
      if (compound_parts(g, parts)) draw_parts(parts, Color::hex(0x7CFC6C, 230), inspecting);
    }
    if (preview) {
      const auto *mesh = g.evaluated_mesh();
      if (mesh && !g.evaluation_pending(0) && mesh->uid.v == fit.mesh_uid && mesh->version == fit.mesh_version)
        draw_parts(fit.parts, ac123::preview_wire_color(false, 230), true);
    }
    if (!c || !c->enabled) return;
    const bool mesh = c->shape == (int)ColliderShape::Mesh;
    // Dynamic Mesh colliders are cooked as hulls. Source triangles could
    // falsely suggest an opening in a moving wall.
    const auto *body = mesh ? g.get<Rigidbody>() : nullptr;
    if (mesh && (!inspecting || (body && body->enabled))) return;
    const Mesh *shape = mesh ? g.evaluated_mesh() : collider_wire(g, *c);
    if (!shape) return;
    const Mat4 &w = g.world_matrix();
    const uint32_t col = Color::hex(0x7CFC6C, is_selected(g.id) ? 255 : 160);
    for (const auto &e : shape->edge_cache())
      line(w.point(shape->positions[e.first]), w.point(shape->positions[e.second]), col, inspecting);
  });
}

/* Round 397: each VRC Light Volume as its box (amber, as the package draws it) and, selected, its voxel grid's centres. */
void Editor::draw_light_volumes() {
  scene_->for_each([&](GameObject &g) {
    const LightVolumeComponent *v = g.get<LightVolumeComponent>();
    if (!v || !v->enabled || !g.active_in_hierarchy()) return;
    const Mat4 &w = g.world_matrix();
    const bool sel = is_selected(g.id);
    const uint32_t col = Color::hex(0xFFB020, sel ? 255 : 150);
    for (int e = 0; e < 12; e++) {  // (the unit cube's edges: two corners differing in one axis)
      const int axis = e / 4, a = (axis + 1) % 3, b = (axis + 2) % 3;
      Vec3 p0(-0.5f), p1(-0.5f);
      p0[a] = p1[a] = (e & 1) ? 0.5f : -0.5f;
      p0[b] = p1[b] = (e & 2) ? 0.5f : -0.5f;
      p1[axis] = 0.5f;
      scene_r3d_.line(w.point(p0), w.point(p1), col, true, 3e-4f);
    }
    if (sel) draw_light_volume_grid(g, *v);
  });
}

/* Round 401: each Reflection Probe as its box (Unity's cyan) and three rings at the probe, cyan with a bake, white without. */
void Editor::draw_reflection_probes() {
  scene_->for_each([&](GameObject &g) {
    const ReflectionProbeComponent *c = g.get<ReflectionProbeComponent>();
    if (!c || !c->enabled || !g.active_in_hierarchy()) return;
    const bool sel = is_selected(g.id);
    const uint32_t col = Color::hex(0x40D0E0, sel ? 255 : 140);
    Vec3 bmin, bmax;
    c->world_box(g, bmin, bmax);
    for (int e = 0; e < 12; e++) {
      const int axis = e / 4, a = (axis + 1) % 3, b = (axis + 2) % 3;
      Vec3 p0 = bmin, p1 = bmin;
      p0[a] = p1[a] = (e & 1) ? bmax[a] : bmin[a];
      p0[b] = p1[b] = (e & 2) ? bmax[b] : bmin[b];
      p1[axis] = bmax[axis];
      scene_r3d_.line(p0, p1, col, true, 3e-4f);
    }
    /* Three rings at the probe: cyan with a bake, white without. */
    const Vec3 at = g.world_position();
    const float r = 0.15f;
    const uint32_t ring_col = reflection_probe_bakes_.count(g.id) ? col : Color::hex(0xFFFFFF, sel ? 200 : 110);
    for (int ring = 0; ring < 3; ring++)
      for (int k = 0; k < 24; k++) {
        const float a0 = (float)k / 24.0f * 2.0f * kPi, a1 = (float)(k + 1) / 24.0f * 2.0f * kPi;
        auto on = [&](float a) { return at + (ring == 0 ? Vec3(std::cos(a), std::sin(a), 0) : ring == 1 ? Vec3(0, std::cos(a), std::sin(a)) : Vec3(std::cos(a), 0, std::sin(a))) * r; };
        scene_r3d_.line(on(a0), on(a1), ring_col, true, 3e-4f);
      }
  });
}

/* A selected volume's voxel centres as dots - each axis at most 32 shown (a fine grid would hide the scene); with a bake
 * (Blendity's or Unity's read back, round 398), each dot its voxel's light (L0, clamped) - the bake previewed. */
void Editor::draw_light_volume_grid(const GameObject &g, const LightVolumeComponent &v) {
  int res[3];
  light_volume_resolution(g, v, res);
  const Mat4 &w = g.world_matrix();
  const auto baked = light_volume_bakes_.find(g.id);
  const LightVolumeSH *sh = baked != light_volume_bakes_.end() && std::memcmp(baked->second.res, res, sizeof(res)) == 0 ? &baked->second : nullptr;
  auto dot_color = [&](int x, int y, int z) {
    if (!sh) return Color::hex(0xFFB020, 140);
    const Vec3 c = sh->l0[(size_t)x + (size_t)res[0] * ((size_t)y + (size_t)res[1] * (size_t)z)];
    auto ch = [](float f) { return std::clamp(linear_to_srgb(std::max(0.0f, f)), 0.0f, 1.0f); };
    return Color::rgba(ch(c.x), ch(c.y), ch(c.z), 0.9f);
  };
  const int step[3] = {(res[0] + 31) / 32, (res[1] + 31) / 32, (res[2] + 31) / 32};  // (review 397: res / 32 had shown up to 63 an axis)
  for (int z = 0; z < res[2]; z += step[2])
    for (int y = 0; y < res[1]; y += step[1])
      for (int x = 0; x < res[0]; x += step[0])
        scene_r3d_.point(w.point(Vec3((x + 0.5f) / res[0] - 0.5f, (y + 0.5f) / res[1] - 0.5f, (z + 0.5f) / res[2] - 0.5f)), sh ? 3.0f : 2.0f, dot_color(x, y, z));
}

/* An export's collider: the object's ColliderComponent as a mesh named as `o`'s engine reads it (no materials, no
 * skin: engines hide and collide it). */
void Editor::add_collider_item(GameObject &g, const Mesh &m, const ExportItem &it, const ExportOptions &o, std::vector<ExportItem> &items, std::vector<std::shared_ptr<Mesh>> &keep) {
  const ColliderComponent *c = g.get<ColliderComponent>();
  /* (review 363: with its LODs exported, the collider follows LOD0's name - Unreal's UCX_ names the render mesh) */
  const std::string object = exports_lods(g, o) ? lod_export_name(g.name, 0) : g.name;
  if (!o.collider_names) return;
  if (ac123::attach_export(g, object, items.back())) return;
  std::vector<ColliderPart> parts;
  if (compound_parts(g, parts, &m)) {
    const Mat4 world = it.world;  // Appending can relocate the owner.
    int index = 0;
    for (const auto &p : parts) {
      ColliderComponent local;
      local.shape = p.shape;
      local.center = Vec3(0, 0, 0);
      local.size = p.size;
      local.radius = p.radius;
      local.height = p.height;
      auto mesh = collider_mesh(local, m);
      if (!mesh) continue;
      ExportItem item;
      item.name = o.collider_names == 2 ? "UCX_" + object + strprintf("_%02d", index++) :
          collider_export_name(o.collider_names, p.shape, object + "_part_" + std::to_string(p.id));
      if (item.name.empty()) continue;
      for (Vec3 &v : mesh->positions) v = p.rotation.rotate(v) + p.center;
      mesh->touch();
      keep.push_back(mesh);
      item.mesh = mesh.get();
      item.world = world;
      item.outline = item.collider = true;
      items.push_back(item);
    }
    return;
  }
  if (!c || !c->enabled || c->shape < 0 || c->shape > int(ColliderShape::Mesh)) return;
  const std::string name = collider_export_name(o.collider_names, c->shape, object);
  if (name.empty()) return;
  std::shared_ptr<Mesh> shape = collider_mesh(*c, m);
  if (!shape) return;
  keep.push_back(shape);
  ExportItem ci;
  ci.name = name;
  ci.mesh = shape.get();
  ci.world = it.world;
  ci.outline = true;  // (no lightmap of its own, as an Outline's shell)
  ci.collider = true;
  items.push_back(ci);
}

/* Generate Lighting with nothing to bake: why, and its Fix - once for a lighting key under Auto Generate (review 362: a
 * refusal a second); "Contribute GI on but hidden" said as itself (review 362: Mark Static had no answer for it). */
void Editor::bake_refuse_empty() {
  const uint64_t key = lightmap_scene_key();
  if (scene_->lighting.auto_generate && key == bake_refused_key_) return;
  bake_refused_key_ = key;
  int hidden = 0;
  scene_->for_each([&](GameObject &g) {
    const MeshRenderer *mr = g.get<MeshRenderer>();
    hidden += mr && mr->contribute_gi && (!mr->enabled || !mr->show_in_renders || !g.active_in_hierarchy()) ? 1 : 0;
  });
  if (hidden) return refuse(strprintf("Generate Lighting: the %d mesh(es) with Contribute GI on are hidden from renders or inactive - show them to bake them.", hidden), "", "");
  refuse("Generate Lighting: no object has Contribute GI on (Unity's Static) - mark the still meshes, or tick it in their MeshRenderer.", "lighting markstatic",
         "Mark Static Meshes");
}

/* Something above `g` (or itself) moves it: a Rigidbody, an Animation, a moving script (review 362: a windmill's blades
 * and a door had been marked still). */
static bool moves(const GameObject &g) {
  for (const GameObject *a = &g; a; a = a->parent)
    if (a->get<Rigidbody>() || a->get<Animation>() || a->get<Oscillator>() || a->get<PlayerController>()) return true;
  return false;
}

/* An export's LOD levels: the object's own item renamed <name>_LOD0, each next level a decimated copy beside it (its
 * skin made again for its vertices) - Unity's and Unreal's import read the suffix. Nothing without an LOD Group. */
bool Editor::exports_lods(const GameObject &g, const ExportOptions &o) {
  const LODGroupComponent *lg = g.get<LODGroupComponent>();
  return o.lods && lg && lg->enabled && lg->levels >= 2 && meshops::decimate_available();  // (review 363: no full copies where nothing decimates)
}

void Editor::add_lod_items(GameObject &g, const Mesh &m, std::vector<ExportItem> &items, size_t index, const ExportOptions &o, GameObject *arm, const SkinModifier *skm) {
  if (!exports_lods(g, o) || index >= items.size()) return;
  const LODGroupComponent *lg = g.get<LODGroupComponent>();
  ExportItem &base = items[index];
  base.name = lod_export_name(g.name, 0);
  const ExportItem copy = base;
  for (int level = 1; level < std::clamp(lg->levels, 1, LODGroupComponent::kMax); level++) {
    ExportItem li = copy;
    li.collision.reset();  // Only LOD0 owns the compound.
    li.name = lod_export_name(g.name, level);
    li.mesh = lod_mesh(*lg, m, level);
    if (arm && skm) li.skin = export_skin_of(*arm, *li.mesh, g, *skm);
    items.push_back(li);
  }
}

/* lighting markstatic: Contribute GI on every mesh that stays still - no Rigidbody, no Skin, no Animation of its own
 * (Unity's Static flag; what Generate Lighting bakes). */
void Editor::mark_static_meshes() {
  int n = 0;
  scene_->for_each([&](GameObject &g) {
    MeshRenderer *mr = g.get<MeshRenderer>();
    if (!mr || mr->contribute_gi || !g.active_in_hierarchy() || g.get<SkinModifier>() || !g.get<MeshFilter>() || moves(g)) return;
    mr->contribute_gi = true;
    n++;
  });
  if (!n) return Log::info("Mark Static: every still mesh contributes GI already (or there are none)");
  mark_changed("Mark Static");
  Log::info("Mark Static: %d still mesh(es) now Contribute GI - Generate Lighting bakes them", n);
}

}  // namespace bl
