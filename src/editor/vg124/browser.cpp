// SPDX-License-Identifier: GPL-2.0-or-later
#include "browser.h"
#include "integration.h"
#include "../editor.h"
#include "../../scene/ac123/save.h"

#include <algorithm>
#include <climits>
#include <unordered_map>

namespace bl::vg124 {

static std::string folded(std::string s) {
  for (char &c : s)
    if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
  return s;
}

bool BrowserState::visible(GroupId id) const { return id && (solo ? solo == id : !hidden.count(id)); }

bool BrowserState::toggle_enabled(Model &model, size_t i) {
  if (model.revision != revision_ || i >= model.groups.size() || i >= rows.size() || !rows[i].unique) return false;
  Group &g = model.groups[i];
  if (g.locked || g.id != rows[i].id || model.revision == UINT64_MAX) return false;
  g.enabled = !g.enabled;
  ++model.revision;
  return true;
}

bool BrowserState::refresh(const Model &model, const ProfileCatalog &catalog, Id scene, Id edit, bool slice,
                           float y, const std::function<BrowserMember(const Member &)> &resolve) {
  const bool reset = !ready_ || scene_ != scene || query_ != query || slice_ != slice || (slice && y_ != y);
  const bool rebuild = !ready_ || scene_ != scene || edit_ != edit || revision_ != model.revision ||
                       rows.size() != model.groups.size();
  if (!rebuild && !reset) return false;
  if (rebuild) {
    if (ready_ && scene_ != scene) {
      hidden.clear();
      solo = 0;
    }
    std::unordered_map<GroupId, int> counts;
    for (const Group &g : model.groups) ++counts[g.id];
    if (counts[solo] != 1) solo = 0;
    std::unordered_map<MemberId, const Member *> members;
    for (const Member &m : model.members)
      if (!members.emplace(m.id, &m).second) members[m.id] = nullptr;
    std::unordered_map<std::string, std::string> purposes;
    for (const Profile &p : catalog.profiles)
      if (p.id) purposes.emplace(std::to_string(p.id), p.purpose);

    rows.clear();
    rows.reserve(model.groups.size());
    std::unordered_map<MemberId, BrowserMember> resolved;
    for (const Group &g : model.groups) {
      BrowserRow &row = rows.emplace_back();
      row.id = g.id;
      row.unique = g.id && counts[g.id] == 1;
      row.search = g.label + "\n" + std::to_string(g.id);
      for (const auto &key : g.profile_keys) {
        if (!row.purpose.empty()) row.purpose += ", ";
        auto it = purposes.find(key);
        row.purpose += it == purposes.end() ? "Missing profile" : it->second;
      }
      if (g.profile_keys.empty()) row.purpose = "No profile";
      std::unordered_set<MemberId> seen;
      for (MemberId id : g.members) {
        row.search += "\n" + std::to_string(id);
        const Member *m = members[id];
        if (!id || !m || !seen.insert(id).second) {
          ++row.missing;
          continue;
        }
        auto entry = resolved.try_emplace(id);
        if (entry.second && m->owner && resolve) entry.first->second = resolve(*m);
        const auto &info = entry.first->second;
        row.search += "\n" + m->label + "\n" + std::to_string(m->owner) + "\n" + info.owner;
        if (info.spans.empty()) ++row.missing;
        row.spans.insert(row.spans.end(), info.spans.begin(), info.spans.end());
      }
      row.search = folded(row.search + "\n" + row.purpose);
    }
    ready_ = true;
    scene_ = scene;
    edit_ = edit;
    revision_ = model.revision;
  }
  query_ = query;
  slice_ = slice;
  y_ = y;
  const auto needle = folded(query);
  matches.clear();
  for (size_t i = 0; i < rows.size(); ++i) {
    const auto &row = rows[i];
    if (row.search.find(needle) == std::string::npos) continue;
    if (slice && std::none_of(row.spans.begin(), row.spans.end(),
                              [y](auto span) { return span.first <= y && y <= span.second; }))
      continue;
    matches.push_back(i);
  }
  return reset;
}

std::pair<int, int> BrowserState::range(int offset, int height, int stride) const {
  if (height <= 0 || stride <= 0) return {};
  const int n = int(std::min<size_t>(matches.size(), INT_MAX / stride));
  offset = std::max(0, offset);
  return {std::min(n, offset / stride),
          int(std::min<int64_t>(n, (int64_t(offset) + height + stride - 1) / stride))};
}

static void add_span(BrowserMember &info, const Mat4 &world, Vec3 half, const std::vector<Vec3> *points) {
  AABB bounds;
  if (points) {
    for (Vec3 p : *points) bounds.add(world.point(p));
  } else {
    bounds = AABB{-half, half}.transformed(world);
  }
  if (bounds.valid() && std::isfinite(bounds.min.y) && std::isfinite(bounds.max.y))
    info.spans.emplace_back(bounds.min.y, bounds.max.y);
}

static BrowserMember describe_member(const Scene &scene, const Member &m,
                                     std::unordered_map<OwnerId, ac123::Compound> &sets) {
  BrowserMember info;
  const GameObject *owner = scene.find(m.owner);
  if (!owner) return info;
  info.owner = owner->name;
  const Mat4 &world = owner->world_matrix();
  if (m.shape == Shape::Box || m.shape == Shape::Convex) {
    add_span(info, world * m.local, m.half_extents, m.shape == Shape::Box ? nullptr : &m.vertices);
    return info;
  }
  auto entry = sets.try_emplace(m.owner);
  auto &set = entry.first->second;
  if (entry.second && !ac123::installed_compound(*owner, set)) set = {};
  for (const auto &p : set.parts) {
    if (!p.trigger || (m.shape != Shape::AllTriggers && p.id != m.part)) continue;
    const Mat4 transform = world * Mat4::trs(p.center, p.rotation, {1, 1, 1});
    if (p.shape == ac123::Shape::Sphere || p.shape == ac123::Shape::Capsule) {
      // Project the round cap and axial segment separately onto world Y.
      const float *a = transform.m;
      float extent = p.radius * std::hypot(a[1], a[5], a[9]);
      if (p.shape == ac123::Shape::Capsule) extent += std::abs(a[5]) * std::max(0.f, p.height * 0.5f - p.radius);
      info.spans.emplace_back(a[13] - extent, a[13] + extent);
      continue;
    }
    add_span(info, transform, p.size * 0.5f, p.shape == ac123::Shape::Hull ? &p.hull.vertices : nullptr);
  }
  return info;
}

void draw_browser(Editor &editor, ui::Context &u, Recti r, BrowserState &view) {
  auto &state = editor_state(editor);
  Scene &scene = editor.scene();
  Model &model = scene.volume_groups;
  const int h = u.row_h(), gap = u.px(3), step = h + gap;
  if (r.w < u.px(200) || r.h < 2 * step + h) {
    u.label(r, "Expand Volume Groups");
    return;
  }
  u.push_id("volume_browser");
  const int reset_width = u.px(72);
  u.text_field(u.id("search"), {r.x, r.y, r.w - reset_width - gap, h}, view.query, nullptr,
               "Group, member, owner or purpose");
  if (u.button({r.right() - reset_width, r.y, reset_width, h}, view.solo ? "End solo" : "Show all")) {
    if (!view.solo) view.hidden.clear();
    view.solo = 0;
  }

  const int half = r.w / 2;
  if (u.button({r.x, r.y + step, half - gap, h}, "Floor Y (m)", state.floor_filter))
    state.floor_filter = !state.floor_filter;
  if (u.float_field(u.id("slice"), {r.x + half, r.y + step, r.w - half, h}, state.floor_y))
    state.floor_filter = true;

  const auto scroll = u.id("groups");
  std::unordered_map<OwnerId, ac123::Compound> sets;
  if (view.refresh(model, scene.volume_profiles, scene.serial, editor.volume_revision(), state.floor_filter,
                   state.floor_y, [&](const Member &m) { return describe_member(scene, m, sets); }))
    u.scroll_to(scroll, 0);
  Recti list{r.x, r.y + 2 * step, r.w, r.h - 2 * step};
  const int stride = 2 * step;
  const int content = int(std::min<size_t>(view.matches.size(), INT_MAX / stride)) * stride;
  if (view.matches.empty())
    u.label({list.x, list.y, list.w, h}, model.groups.empty() ? "No volume groups" : "No matching groups");
  const int offset = u.begin_scroll(scroll, list, content);
  const auto limits = view.range(offset, list.h, stride);
  const int right = list.right() - u.px(16), button = std::min(u.px(54), list.w / 5);
  const bool editable = editor.volume_editable();
  for (int j = limits.first; j < limits.second; ++j) {
    const size_t i = view.matches[j];
    const auto &row = view.rows[i];
    const Group &g = model.groups[i];
    u.push_id(u.id(g.id));
    const int top = list.y + (j * stride - offset);
    u.canvas.fill_rect({list.x, top, u.px(6), h}, Color::from(g.color.xyz()));
    const int x = list.x + u.px(9);
    if (u.button_enabled({x, top, right - 3 * button - x - gap, h},
                         g.label.empty() ? "#" + std::to_string(g.id) : g.label, row.unique, "Invalid group ID",
                         state.active == g.id))
      open_editor(editor, EditorPage::Inspector, g.id);
    if (u.button_enabled({right - 3 * button, top, button - gap, h}, "Solo", row.unique, "Invalid group ID",
                         view.solo == g.id)) {
      view.solo = view.solo == g.id ? 0 : g.id;
      state.overlay = true;
    }
    if (u.button_enabled({right - 2 * button, top, button - gap, h}, view.hidden.count(g.id) ? "Show" : "Hide",
                         row.unique && !view.solo, "Requires a valid ID and Solo off")) {
      if (!view.hidden.erase(g.id)) view.hidden.insert(g.id);
      state.overlay = true;
    }
    if (u.button_enabled({right - button, top, button, h}, g.enabled ? "On" : "Off",
                         editable && row.unique && !g.locked, "Requires an editable unlocked group", g.enabled) &&
        view.toggle_enabled(model, i))
      editor.volume_commit("Toggle volume group");
    std::string summary = std::to_string(g.members.size()) + " members";
    if (row.missing) summary += " (" + std::to_string(row.missing) + " missing)";
    u.label({x, top + step, right - x, h}, summary + "  |  " + row.purpose);
    u.pop_id();
  }
  u.end_scroll();
  u.pop_id();
}
}  // namespace bl::vg124
