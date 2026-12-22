// SPDX-License-Identifier: GPL-2.0-or-later
#include "inspector.h"
#include "../editor.h"
#include "controller.h"
#include "../../scene/ac123/profiles.h"

#include <algorithm>
#include <map>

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
}  // namespace

void choose_preset(InspectorOptions &o, int preset) {
  if (preset < 0 || preset >= preset_count) return;
  const auto settings = profile_defaults(static_cast<ProfileId>(preset));
  o.preset = preset;
  o.limit = settings.limit;
  o.padding = settings.padding;
}

std::string inspector_problem(const InspectorOptions &o) {
  if (o.preset < 0 || o.preset >= preset_count) return "Choose a preset.";
  if (o.limit < 1 || o.limit > 64) return "Choose 1 to 64 parts.";
  if (!finite_bits(o.padding) || o.padding < 0 || o.padding > 1) return "Use padding from 0 to 1 m.";
  if (!finite_bits(o.height) || !finite_bits(o.radius) || o.radius <= 0 || o.height <= 2 * o.radius)
    return "Set avatar height above twice its radius.";
  return {};
}

std::string applied_label(bool saved, int count) {
  if (!saved) return "No compound applied";
  if (count <= 0) return "Inactive. Enable or refit the saved compound.";
  return "Applied parts: " + std::to_string(count);
}

bool draw_settings(ui::Context &u, ui::Layout &lay, InspectorOptions &o) {
  const char *names[preset_count];
  for (int i = 0; i < preset_count; ++i) names[i] = profile_name(static_cast<ProfileId>(i));
  int preset = std::clamp(o.preset, 0, preset_count - 1);
  if (u.combo(u.id("profile"), field(u, lay, "Preset"), preset, names, preset_count))
    choose_preset(o, preset);
  u.int_field(u.id("limit"), field(u, lay, "Part limit"), o.limit, 1, 64);
  u.float_field(u.id("pad"), field(u, lay, "Padding (m)"), o.padding, 0.005f, 0, 1);
  u.float_field(u.id("radius"), field(u, lay, "Avatar radius (m)"), o.radius, 0.01f, 0.001f, 100);
  u.float_field(u.id("height"), field(u, lay, "Avatar height (m)"), o.height, 0.01f, 0.002f, 1000);
  auto profile = profile_defaults(static_cast<ProfileId>(preset));
  profile.limit = o.limit;
  profile.padding = o.padding;
  u.tooltip("Total height including both caps.");
  message(u, lay, describe_profile(profile));
  const auto problem = inspector_problem(o);
  message(u, lay, problem);
  if (o.padding > 0) message(u, lay, "Check openings. Reduce padding if blocked.");
  return problem.empty();
}

bool edit_part(ui::Context &u, ui::Layout &lay, Part &p) {
  bool changed = false;
  auto vector = [&](const char *label, Vec3 &value, float low, float speed) {
    auto r = field(u, lay, label);
    bool edited = false;
    for (int i = 0; i < 3; ++i) {
      Recti cell{r.x + i * r.w / 3, r.y, std::max(1, r.w / 3 - u.px(2)), r.h};
      edited |= u.float_field(u.id(std::string(label) + char('x' + i)), cell, value[i], speed, low, 1e5f);
    }
    return edited;
  };
  changed |= u.toggle_row(lay.row(), "Lock part", p.locked);
  if (p.locked) {
    message(u, lay, "Unlock to adjust this part.");
    return changed;
  }
  changed |= vector("Center (m)", p.center, -1e5f, 0.01f);
  Vec3 angles = p.rotation.to_euler();
  if (vector("Angles (deg)", angles, -3600, 1.f)) {
    p.rotation = Quat::euler(angles);
    changed = true;
  }
  if (p.shape == Shape::Box) changed |= vector("Size (m)", p.size, 0.002f, 0.01f);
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

static void pending_controls(Editor &editor, ui::Context &u, ui::Layout &lay, const Compound &set, int &index) {
  auto &c = editor.auto_colliders();
  message(u, lay, "Pending preview. Apply to save changes.");
  if (set.sampled) message(u, lay, "Sampled fit. Inspect thin walls and gaps.");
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
  if (u.button(lay.row(), "Apply Pending Parts")) c.apply(editor);
}

void draw_inspector(Editor &editor, ui::Context &u, ui::Layout &lay, uint64_t owner, int &index) {
  auto &c = editor.auto_colliders();
  message(u, lay, c.status);
  const auto *pending = c.pending(owner);
  if (c.busy()) message(u, lay, "Working " + std::to_string(c.progress()) + "%. Saved parts unchanged.");
  else if (pending && !pending->parts.empty()) {
    const char *views[] = {"Off", "Collision", "Coverage", "Excess", "Overlap", "Cost", "Clearance"};
    int mode = (int)c.overlay.mode;
    if (u.combo(u.id("overlay"), field(u, lay, "Preview"), mode, views, 7)) {
      c.overlay.mode = static_cast<OverlayMode>(mode);
      u.redraw = true;
    }
    pending_controls(editor, u, lay, *pending, index);
  } else {
    u.toggle_row(lay.row(), "Automatic refit preview", c.auto_refit);
    if (draw_settings(u, lay, c.options) && u.button(lay.row(), "Generate Preview")) {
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
    int limit = (int)std::min<uint64_t>(c.scene_limit, 1000000);
    if (u.int_field(u.id("scene_limit"), field(u, lay, "Scene parts"), limit, 1, 1000000))
      c.scene_limit = limit;
    if (draw_settings(u, lay, c.options) && u.button(lay.row(), "Preview Selected Objects")) {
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
      message(u, lay, name + " failed. Review mesh and budget.");
      for (const auto &d : row->result.diagnostics) message(u, lay, d.repair);
      continue;
    }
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
