// SPDX-License-Identifier: GPL-2.0-or-later
#include "inspector.h"
#include "../editor.h"
#include "controller.h"
#include "../../scene/ac123/profiles.h"
#include "../../scene/ac123/save.h"

#include "../../../extern/fast_float/fast_float.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>
#include <locale>
#include <map>
#include <sstream>

namespace bl::ac123 {
namespace {
constexpr int preset_count = 8;

Recti field(ui::Context &u, ui::Layout &lay, const char *label) {
  auto r = lay.row();
  int width = std::min(u.px(118), r.w / 2);
  u.label({r.x, r.y, width, r.h}, label);
  return {r.x + width, r.y, r.w - width, r.h};
}

void message(ui::Context &u, ui::Layout &lay, const std::string &text) {
  if (text.empty()) return;
  u.label(lay.row(), text);
  u.tooltip(text);
}

void load_settings(InspectorOptions &o, const ProfileSettings &settings) {
  o.preset = static_cast<int>(settings.id);
  o.limit = settings.limit;
  o.padding = settings.padding;
  o.max_missed = settings.max_missed;
  o.max_excess = settings.max_excess;
  o.tools.invalid_missed.reset();
  o.tools.invalid_excess.reset();
}

bool valid_distance(double value) {
  return finite_bits(value) && value >= 0 && value <= 1000000;
}

// The float scrubber would round the double fit thresholds even on an unchanged Tab.
std::string metres(double value) {
#if defined(__cpp_lib_to_chars) || (defined(_MSC_VER) && _MSC_VER >= 1924)
  char buffer[64];
  auto result = std::to_chars(buffer, buffer + sizeof(buffer), value);
  if (result.ec == std::errc{}) return {buffer, result.ptr};
#endif
  std::ostringstream stream;
  stream.imbue(std::locale::classic());
  stream.precision(std::numeric_limits<double>::max_digits10);
  stream << value;
  return stream.str();
}

void distance_field(ui::Context &u, ui::Layout &lay, const char *label, const char *tip,
                    double &value, std::optional<std::string> &invalid) {
  auto text = invalid ? *invalid : metres(value);
  if (u.text_field(u.id(label), field(u, lay, label), text)) {
    double parsed = 0;
    const char *end = text.data() + text.size();
    const auto result = fast_float::from_chars(text.data(), end, parsed);
    if (result.ec == std::errc{} && result.ptr == end && valid_distance(parsed)) {
      value = parsed;
      invalid.reset();
    } else {
      invalid = text;
    }
  }
  u.tooltip(tip);
}

void distance_summary(ui::Context &u, ui::Layout &lay, const InspectorOptions &o) {
  message(u, lay, "Max missed " + metres(o.max_missed) + " m / excess " + metres(o.max_excess) + " m");
}
}  // namespace

std::string fit_advice(const Diagnostic &d) {
  if (d.code != "error" || d.units != "m" || !d.observed || !d.limit) return d.repair;
  return "Distance " + metres(*d.observed) + " m exceeds " + metres(*d.limit) +
         " m. Allow more parts or split the mesh. For excess distance, reduce padding.";
}

void choose_preset(InspectorOptions &o, int preset) {
  if (preset < 0 || preset >= preset_count) return;
  load_settings(o, profile_defaults(static_cast<ProfileId>(preset)));
  if (preset == static_cast<int>(ProfileId::Architecture)) o.limit = kMaxParts;
  // A new stair preset allows one ordinary rise. Loading saved settings keeps the stored limits.
  if (preset == static_cast<int>(ProfileId::Stairs)) o.max_missed = 0.2;
}

std::string inspector_problem(const InspectorOptions &o) {
  if (o.preset < 0 || o.preset >= preset_count) return "Choose a preset.";
  if (o.limit < 1) return "Choose a positive part budget or Auto.";
  if (!finite_bits(o.padding) || o.padding < 0 || o.padding > 1) return "Use padding from 0 to 1 m.";
  if (o.tools.invalid_missed || !valid_distance(o.max_missed)) return "Enter missed distance from 0 to 1000000 m.";
  if (o.tools.invalid_excess || !valid_distance(o.max_excess)) return "Enter excess distance from 0 to 1000000 m.";
  if (!finite_bits(o.height) || !finite_bits(o.radius) || o.radius <= 0 || o.height <= 2 * o.radius)
    return "Set avatar height above twice its radius.";
  return {};
}

std::string applied_label(bool saved, int count) {
  if (!saved) return "No compound applied";
  if (count <= 0) return "Inactive. Enable or refit the saved compound.";
  return "Applied parts: " + std::to_string(count);
}

std::string checked_geometry_label(const GameObject &owner) {
  if (owner.get<ColliderComponent>()) return "Single Collider takes priority. Remove the conflict.";
  Compound checked;
  bool inactive = false;
  if (!installed_compound(owner, checked, &inactive))
    return inactive ? "No active parts. Enable solids or triggers." : "Jolt skips this object. Refit or remove the compound.";
  const auto *body = owner.get<Rigidbody>();
  if (checked.moving != bool(body && body->enabled))
    return "Jolt skips this object. Match the Rigidbody and preset or remove the compound.";
  return applied_label(true, (int)checked.parts.size()) + ". Geometry matches.";
}

static bool enabled_body(const GameObject *owner) {
  const auto *body = owner ? owner->get<Rigidbody>() : nullptr;
  return body && body->enabled;
}

static void moving_preset(ui::Context &u, ui::Layout &lay, InspectorOptions &options) {
  const int moving = static_cast<int>(ProfileId::MovingObjects);
  if (options.preset == moving) return;
  if (u.button(lay.row(), "Use Moving Objects")) {
    choose_preset(options, moving);
    u.redraw = true;
  }
  u.tooltip("Load Moving Objects defaults for this preview. The controller checks each selected object.");
}

bool draw_settings(ui::Context &u, ui::Layout &lay, InspectorOptions &o) {
  const char *names[preset_count];
  for (int i = 0; i < preset_count; ++i) names[i] = profile_name(static_cast<ProfileId>(i));
  int preset = std::clamp(o.preset, 0, preset_count - 1);
  if (u.combo(u.id("profile"), field(u, lay, "Preset"), preset, names, preset_count))
    choose_preset(o, preset);
  int budget = o.limit == kMaxParts ? 0 : o.limit;
  if (u.int_field(u.id("limit"), field(u, lay, "Parts (0 auto)"), budget, 0, kMaxParts))
    o.limit = budget ? budget : kMaxParts;
  u.tooltip("Zero uses as many parts as needed. Enter a positive budget to limit this fit.");
  u.float_field(u.id("pad"), field(u, lay, "Padding (m)"), o.padding, 0.005f, 0, 1);
  distance_field(u, lay, "Max missed (m)", "How far the source can extend outside collision.",
                 o.max_missed, o.tools.invalid_missed);
  distance_field(u, lay, "Max excess (m)", "How far collision can extend beyond the source.",
                 o.max_excess, o.tools.invalid_excess);
  u.float_field(u.id("radius"), field(u, lay, "Avatar radius (m)"), o.radius, 0.01f, 0.001f, 100);
  u.float_field(u.id("height"), field(u, lay, "Avatar height (m)"), o.height, 0.01f, 0.002f, 1000);
  u.tooltip("Total height including both caps.");
  if (u.button(lay.row(), "Reset Fit Defaults")) choose_preset(o, preset);
  u.tooltip("Restore this preset's part limit, padding and distances. Keep avatar size.");
  auto profile = profile_defaults(static_cast<ProfileId>(preset));
  profile.limit = o.limit;
  profile.padding = o.padding;
  profile.max_missed = o.max_missed;
  profile.max_excess = o.max_excess;
  if (!o.tools.invalid_missed && !o.tools.invalid_excess) message(u, lay, describe_profile(profile));
  message(u, lay, "Tighter limits can require more parts.");
  message(u, lay, "If refused, try more parts or split the mesh.");
  if (o.padding > 0) message(u, lay, "Padded corners can exceed the excess limit.");
  message(u, lay, "Protected openings and routes still apply.");
  const auto problem = inspector_problem(o);
  message(u, lay, problem);
  if (o.padding > 0) message(u, lay, "Check openings. Reduce padding if blocked.");
  return problem.empty();
}

static bool point_field(ui::Context &u, ui::Layout &lay, const char *label, Vec3 &v,
                        float low = -1e5f, float speed = 0.01f) {
  auto r = field(u, lay, label);
  bool changed = false;
  for (int i = 0; i < 3; ++i) {
    Recti cell{r.x + i * r.w / 3, r.y, std::max(1, r.w / 3 - u.px(2)), r.h};
    changed |= u.float_field(u.id(std::string(label) + char('x' + i)), cell, v[i], speed, low, 1e5f);
  }
  return changed;
}

bool edit_part(ui::Context &u, ui::Layout &lay, Part &p) {
  bool changed = false;
  changed |= u.toggle_row(lay.row(), "Lock part", p.locked);
  if (p.locked) {
    message(u, lay, "Unlock to adjust this part.");
    return changed;
  }
  changed |= point_field(u, lay, "Center (m)", p.center);
  Vec3 angles = p.rotation.to_euler();
  if (point_field(u, lay, "Angles (deg)", angles, -3600, 1.f)) {
    p.rotation = Quat::euler(angles);
    changed = true;
  }
  if (p.shape == Shape::Box) changed |= point_field(u, lay, "Size (m)", p.size, 0.002f, 0.01f);
  if (p.shape == Shape::Sphere || p.shape == Shape::Capsule)
    changed |= u.float_field(u.id("part_radius"), field(u, lay, "Radius (m)"), p.radius, 0.01f, 0.001f, 1e5f);
  if (p.shape == Shape::Capsule)
    changed |= u.float_field(u.id("part_height"), field(u, lay, "Height (m)"), p.height, 0.01f, 0.002f, 1e5f);
  // Tab commits a text field even if the user only walked past it.
  const auto before = p.material;
  u.text_field(u.id("material"), field(u, lay, "Material"), p.material, nullptr, "Inherit");
  changed |= p.material != before;
  int layer = p.layer.value_or(-1);
  if (u.int_field(u.id("layer"), field(u, lay, "Layer (-1 inherit)"), layer, -1, 31)) {
    if (layer < 0) p.layer.reset();
    else p.layer = layer;
    changed = true;
  }
  changed |= u.toggle_row(lay.row(), "Trigger (overlap only)", p.trigger);
  return changed;
}

static void segment_tools(Editor &editor, ui::Context &u, ui::Layout &lay) {
  auto &c = editor.auto_colliders();
  auto &t = c.options.tools;
  if (!u.foldout(lay.row(), "Route clearance", t.route)) return;
  message(u, lay, strprintf("Avatar radius %.3g m, height %.3g m", c.options.radius, c.options.height));
  message(u, lay, "Set avatar size before generating a preview.");
  message(u, lay, "World XYZ (m). Supply a supported path.");
  message(u, lay, "Preview obstacles only. No ground or Play test.");
  bool moved = point_field(u, lay, "Start feet", t.start);
  moved |= point_field(u, lay, "End feet", t.end);
  if (moved) {
    c.status = "Endpoints changed. Check again. Existing requirements remain.";
    // Controller::refresh puts required endpoints before the part cost samples.
    // Only Controller::route appends transient clearance markers after them.
    auto &samples = c.overlay.samples;
    while (!samples.empty() && samples.back().mode == OverlayMode::Clearance) samples.pop_back();
    if (c.overlay.mode == OverlayMode::Clearance) c.overlay.mode = OverlayMode::XRay;
  }
  if (t.start == t.end) {
    message(u, lay, "Choose two different foot positions.");
    return;
  }
  if (u.button(lay.row(), "Check Supported Segment")) {
    WalkGraph graph;
    graph.feet = {t.start, t.end};
    graph.links = {{0, 1, false}};
    graph.complete = true;  // Only this segment, never a claim about alternate paths.
    const auto result = c.route(editor, graph, 0, 1);
    switch (result.state) {
      case SweepState::Clear: c.status = "Clear"; break;
      case SweepState::Caution: c.status = "Caution"; break;
      case SweepState::Blocked: c.status = "Blocked"; break;
      default: c.status = "Unknown. Check geometry and preview again."; break;
    }
    if (result.state != SweepState::Unknown && finite_bits(result.sweep.clearance))
      c.status += strprintf(" / clearance %.4g m", result.sweep.clearance);
    if (result.sweep.blocker) c.status += " / part #" + std::to_string(result.sweep.blocker);
    c.status += " (preview segment only)";
    u.redraw = true;
  }
  if (u.button(lay.row(), "Require Segment Until Apply")) c.require_segment(editor, t.start, t.end);
  u.tooltip("Replace the required segment only if verified. Cancel discards pending changes.");
}

static bool selected_tools(Controller &c, ui::Context &u, ui::Layout &lay, const Compound &set,
                           const Part &p, int &index) {
  auto &t = c.options.tools;
  if (!u.foldout(lay.row(), "Split, merge or delete", t.parts)) return false;
  if (p.locked) {
    message(u, lay, "Unlock the selected part first.");
    return false;
  }
  PartEdit action;
  const int count = (int)set.parts.size();
  if (p.shape == Shape::Box) {
    const char *axes[] = {"X", "Y", "Z"};
    u.combo(u.id("axis"), field(u, lay, "Local axis"), t.axis, axes, 3);
    action.axis = t.axis;
    if (count >= set.limit) message(u, lay, "Increase the part limit before splitting.");
    else if (u.button(lay.row(), "Split Box")) {
      action.action = PartAction::Split;
      // PartTools appends the positive local half regardless of the children's ID order.
      if (c.gesture(p.id, action)) index = count + 1;
      return true;
    }
    if (count > 1) {
      t.other = std::clamp(t.other, 1, count);
      u.int_field(u.id("merge_other"), field(u, lay, "Other part"), t.other, 1, count);
      const auto &other = set.parts[t.other - 1];
      if (other.id == p.id || other.locked || other.shape != Shape::Box)
        message(u, lay, "Choose another unlocked box.");
      else if (u.button(lay.row(), "Merge Boxes")) {
        action.action = PartAction::Merge;
        action.other = other.id;
        const bool earlier = t.other < index;
        if (!c.gesture(p.id, action)) c.status += " Check touching faces, orientation and physics settings.";
        else if (earlier) --index;
        return true;
      }
    }
  } else message(u, lay, "Only boxes can split or merge.");
  if (count == 1) message(u, lay, "Keep at least one part.");
  else if (u.button(lay.row(), "Delete Pending Part")) {
    action.action = PartAction::Delete;
    if (c.gesture(p.id, action)) index = std::min(index, count - 1);
    return true;
  }
  return false;
}

static bool region_tools(Controller &c, ui::Context &u, ui::Layout &lay, const Compound &set, int &index) {
  auto &t = c.options.tools;
  if (!u.foldout(lay.row(), "Add, protect or exclude", t.regions)) return false;
  message(u, lay, "Opposite box corners in local XYZ (m)");
  point_field(u, lay, "Corner A", t.low);
  point_field(u, lay, "Corner B", t.high);
  u.float_field(u.id("region_snap"), field(u, lay, "Snap (m)"), t.snap, 0.01f, 0, 1000);
  u.tooltip("Snap a new box center or both protected corners. Zero disables snapping.");
  PartEdit action;
  action.snap = t.snap;
  action.value = t.low;
  action.corner = t.high;
  action.added.center = (t.low + t.high) * .5f;
  for (int i = 0; i < 3; ++i) action.added.size[i] = std::abs(t.high[i] - t.low[i]);
  const auto size = action.added.size;
  if (std::min({size.x, size.y, size.z}) < 0.002f) {
    message(u, lay, "Separate each coordinate by at least 2 mm.");
  } else {
    const int count = (int)set.parts.size();
    if (count >= set.limit) message(u, lay, "Increase the part limit to add a box.");
    else if (u.button(lay.row(), "Add Box")) {
      action.action = PartAction::Add;
      if (c.gesture(0, action)) index = count + 1;
      return true;
    }
    if (u.button(lay.row(), "Protect Empty Box")) {
      action.action = PartAction::Protect;
      c.gesture(0, action);
      return true;
    }
  }
  message(u, lay, "Exclude or restore a whole closed shell.");
  u.int_field(u.id("shell_face"), field(u, lay, "Face (1+)"), t.face, 1, 1000000);
  u.tooltip("Use the evaluated face number. Keep at least one outer shell.");
  if (!u.button(lay.row(), "Toggle Shell Exclusion")) return false;
  if (c.toggle_shell(size_t(t.face - 1))) index = 1;
  return true;
}

static void scene_parts(Controller &c, ui::Context &u, ui::Layout &lay) {
  int count = c.scene_limit == UINT64_MAX ? 0 : int(std::min<uint64_t>(c.scene_limit, kMaxParts));
  if (u.int_field(u.id("scene_limit"), field(u, lay, "Scene (0 auto)"), count, 0, kMaxParts))
    c.scene_limit = count ? uint64_t(count) : UINT64_MAX;
  u.tooltip("Zero allows any scene part count. Simulation cost is checked separately.");
}

static void scene_limits(Controller &c, ui::Context &u, ui::Layout &lay) {
  if (!u.foldout(lay.row(), "Scene limits", c.options.tools.limits)) return;
  scene_parts(c, u, lay);
  int cost = int(std::min<uint64_t>(c.simulation_limit, 100000000));
  if (u.int_field(u.id("scene_cost"), field(u, lay, "Cost"), cost, 1, 100000000)) c.simulation_limit = cost;
}

static void pending_controls(Editor &editor, ui::Context &u, ui::Layout &lay, const Compound &set, int &index) {
  auto &c = editor.auto_colliders();
  message(u, lay, "Pending preview. Apply to save changes.");
  distance_summary(u, lay, c.options);
  if (set.sampled) message(u, lay, "Sampled fit. Inspect thin walls and gaps.");
  if (u.button(lay.row(), "Apply Pending Parts")) {
    c.apply(editor);
    return;
  }
  const int count = (int)set.parts.size();
  index = std::clamp(index, 1, count);
  u.int_field(u.id("part"), field(u, lay, "Part"), index, 1, count);
  Part p = set.parts[std::clamp(index, 1, count) - 1];
  const char *shapes[] = {"Box", "Sphere", "Capsule", "Hull"};
  message(u, lay, std::string(shapes[(int)p.shape]) + " #" + std::to_string(p.id) +
                  (p.manual ? " (manual)" : " (automatic)"));
  const bool locked = p.locked;
  u.push_id(p.id);
  bool changed = edit_part(u, lay, p);
  u.pop_id();
  if (changed) {
    p.manual = true;
    if (locked && !p.locked) {
      PartEdit unlock;
      unlock.action = PartAction::Unlock;
      if (!c.gesture(p.id, unlock)) c.status = "Unlock refused. Check part constraints.";
    } else if (!valid_part(p) || p.material.size() > 4096) {
      c.status = "Edit rejected. Check dimensions and material.";
    } else {
      c.edit(p);
    }
    u.redraw = true;
    return;
  }
  // A successful gesture replaces the compound and invalidates part references.
  if (selected_tools(c, u, lay, set, p, index) || region_tools(c, u, lay, set, index)) {
    u.redraw = true;
    return;
  }
  segment_tools(editor, u, lay);
  scene_limits(c, u, lay);
  if (c.options.tools.parts || c.options.tools.regions)
    message(u, lay, "Added or split parts may prevent later refits.");
}

void draw_inspector(Editor &editor, ui::Context &u, ui::Layout &lay, uint64_t owner, int &index) {
  auto &c = editor.auto_colliders();
  const auto *pending = c.pending(owner);
  if (!pending || pending->parts.empty()) message(u, lay, c.status);
  if (c.busy()) message(u, lay, "Working " + std::to_string(c.progress()) + "%. Saved parts unchanged.");
  else if (pending && !pending->parts.empty()) {
    bool show = c.overlay.visible && c.overlay.mode != OverlayMode::Off;
    if (u.toggle_row(lay.row(), "Show Preview", show)) {
      c.overlay.visible = show;
      if (show && c.overlay.mode == OverlayMode::Off) c.overlay.mode = OverlayMode::XRay;
      u.redraw = true;
    }
    u.tooltip("Hide or show the pending shapes without applying or discarding them.");
    const char *views[] = {"Off", "Collision only", "Coverage", "Excess", "Overlap", "Cost", "Clearance", "X-ray"};
    int mode = (int)c.overlay.mode;
    if (u.combo(u.id("overlay"), field(u, lay, "Preview"), mode, views, 8)) {
      c.overlay.mode = static_cast<OverlayMode>(mode);
      c.overlay.visible = true;
      u.redraw = true;
    }
    u.tooltip("X-ray dims hidden edges. Collision only hides the scene.");
    pending_controls(editor, u, lay, *pending, index);
    message(u, lay, c.status);
  } else {
    const auto *object = editor.scene().find(owner);
    const auto *saved = object ? object->get<CompoundColliderComponent>() : nullptr;
    const int saved_choice = saved ? saved->stair_choice : 0;
    if (owner != c.options.choice_owner || saved_choice != c.options.saved_choice) {
      c.options.choice_owner = owner;
      c.options.stair_choice = c.options.saved_choice = saved_choice;
    }
    if (saved && saved->data.compare(0, 4, "cc2 ") == 0 && u.button(lay.row(), "Load Saved Fit Settings")) {
      Compound set;
      ProfileSettings settings;
      if (decode_compound(saved->data, owner, set) && decode_profile(set.options, settings) &&
          settings.moving == profile_defaults(settings.id).moving && settings.moving == set.moving &&
          settings.limit == set.limit && settings.padding == set.padding) {
        load_settings(c.options, settings);
        c.options.stair_choice = saved->stair_choice;
        c.status = "Saved fit settings loaded.";
      } else c.status = "Cannot read saved settings. Choose a preset.";
      u.redraw = true;
    }
    if (enabled_body(object)) moving_preset(u, lay, c.options);
    if (!saved) u.toggle_row(lay.row(), "Automatic refit preview", c.auto_refit);
    else {
      const char *timings[] = {"Adaptive", "Continuous", "Manual"};
      int timing = std::clamp(saved->collision_timing, 0, 2);
      if (u.combo(u.id("timing"), field(u, lay, "Collision updates"), timing, timings, 3) &&
          c.set_timing(editor, owner, timing)) return;
      if (timing == 2) message(u, lay, c.collision_stale(owner) ? "Outdated. Regenerate and Apply." : "Manual. Regenerate after editing.");
    }
    const bool valid = draw_settings(u, lay, c.options);
    const bool stairs = c.options.preset == static_cast<int>(ProfileId::Stairs);
    if (stairs) {
      const char *choices[] = {"Automatic", "Ramp", "Individual Steps", "Hybrid", "Mesh"};
      int choice = std::clamp(c.options.stair_choice, 0, 4);
      if (u.combo(u.id("stairs"), field(u, lay, "Stair shape"), choice, choices, 5))
        c.options.stair_choice = choice;
      if (choice == 3)
        message(u, lay, "Separate player and prop filters unavailable. Use one shared shape.");
      if (choice == 0 || choice == 1)
        message(u, lay, "For a ramp, allow enough missed distance for one rise.");
    }
    const char *problem = object ? body_problem(*object, c.options.preset) : "Select the mesh again.";
    if (problem) message(u, lay, problem);
    else if (stairs && c.options.stair_choice == 4) {
      if (u.button(lay.row(), "Use Mesh Collider")) {
        std::string error;
        if (editor.set_collision_type(owner, CollisionType::Mesh, true, error)) {
          c.cancel();
          return;
        }
        c.status = error.empty() ? "Mesh collision is already active." : error;
      }
    } else if (valid && u.button(lay.row(), saved && saved->collision_timing == 2 ? "Regenerate" : "Generate Preview")) {
      index = 1;
      c.preview(editor, owner);
    }
  }
  if (u.button(lay.row(), "Cancel and Return to Basic")) {
    c.cancel();
    c.options.advanced = false;
    index = 1;
  }
}

void draw_batch_inspector(Editor &editor, ui::Context &u, ui::Layout &lay,
                          const std::vector<GameObject *> &selection) {
  auto &c = editor.auto_colliders();
  const auto rows = c.batch.rows();
  // Completion sets status to the initial summary. Prefer the live selection count.
  const auto summary = rows.empty() ? std::string{} : c.batch.summary();
  if (!c.busy() && !rows.empty() && c.status == summary) c.status.clear();
  message(u, lay, c.status);
  if (!c.busy() && rows.empty()) {
    if (std::any_of(selection.begin(), selection.end(), enabled_body)) moving_preset(u, lay, c.options);
    scene_parts(c, u, lay);
    const bool valid = draw_settings(u, lay, c.options);
    size_t incompatible = 0;
    const char *reason = nullptr;
    for (const auto *object : selection) {
      if (const char *problem = body_problem(*object, c.options.preset)) {
        ++incompatible;
        reason = problem;
      }
    }
    if (reason) message(u, lay, std::to_string(incompatible) + " incompatible. " + reason);
    // The controller keeps incompatible rows visible in a mixed batch.
    if (valid && incompatible < selection.size() && u.button(lay.row(), "Preview Selected Objects")) {
      std::vector<uint64_t> ids;
      for (const auto *object : selection) ids.push_back(object->id);
      c.options.failures_only = false;
      c.preview_batch(editor, ids);
    }
    return;
  }
  if (u.button(lay.row(), "Cancel Batch")) {
    c.cancel();
    return;
  }
  if (c.busy()) {
    message(u, lay, "Working " + std::to_string(c.progress()) + "%. Saved parts unchanged.");
    return;
  }
  message(u, lay, summary);
  if (!c.options.failures_only && std::any_of(rows.begin(), rows.end(), [](const auto *row) {
        return row->status == Status::Ready && !row->chosen;
      })) message(u, lay, "Check ready objects to apply.");
  distance_summary(u, lay, c.options);
  u.toggle_row(lay.row(), "Show failures only", c.options.failures_only);
  std::map<uint64_t, GameObject *> selected;
  for (auto *object : selection) selected.emplace(object->id, object);
  bool chosen = false;
  for (const auto *row : rows) {
    const auto id = row->input->token.owner;
    auto it = selected.find(id);
    if (it == selected.end() || rows.size() != selected.size()) {
      message(u, lay, "Selection changed. Cancel and preview again.");
      return;
    }
    auto name = it->second->name + " #" + std::to_string(id);
    if (row->status != Status::Ready) {
      message(u, lay, name + " failed. Check the fit limits and geometry.");
      for (const auto &d : row->result.diagnostics) message(u, lay, fit_advice(d));
      continue;
    }
    for (const auto &d : row->result.diagnostics)
      if (d.code == "stairs.hybrid_shared") message(u, lay, name + ". " + d.repair);
    if (c.options.failures_only) continue;
    bool include = row->chosen;
    u.push_id(id);
    if (u.toggle_row(lay.row(), name, include)) c.batch.choose(id, include);
    u.pop_id();
    chosen |= row->chosen;
  }
  if (chosen && u.button(lay.row(), "Apply Checked Objects")) c.apply_batch(editor);
}
}  // namespace bl::ac123
