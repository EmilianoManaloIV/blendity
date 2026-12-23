// SPDX-License-Identifier: GPL-2.0-or-later
#include "pick.h"
#include "commands.h"
#include "integration.h"
#include "../editor.h"
#include "../ui.h"
#include "../../scene/vg124/baked.h"

#include <algorithm>
#include <array>
#include <limits>
#include <iterator>
#include <map>
#include <set>
#include <string_view>
#include <unordered_set>

namespace bl::vg124 {
namespace {

bool affine(const Mat4 &matrix) {
  for (float value : matrix.m)
    if (!finite_bits(value)) return false;
  return matrix.m[3] == 0 && matrix.m[7] == 0 && matrix.m[11] == 0 && matrix.m[15] == 1;
}

double turn(Vec2 a, Vec2 b, Vec2 c) {
  return (double(b.x) - a.x) * (double(c.y) - a.y) -
         (double(b.y) - a.y) * (double(c.x) - a.x);
}

std::vector<Vec2> footprint_hull(std::vector<Vec2> points) {
  std::sort(points.begin(), points.end(), [](Vec2 a, Vec2 b) {
    return a.x == b.x ? a.y < b.y : a.x < b.x;
  });
  points.erase(std::unique(points.begin(), points.end(), [](Vec2 a, Vec2 b) {
    return a.x == b.x && a.y == b.y;
  }), points.end());
  std::vector<Vec2> result;
  if (points.size() < 3) return result;
  for (Vec2 point : points) {
    while (result.size() >= 2 && turn(result[result.size() - 2], result.back(), point) <= 0)
      result.pop_back();
    result.push_back(point);
  }
  const std::size_t lower = result.size();
  for (std::size_t i = points.size(); i > 1; --i) {
    Vec2 point = points[i - 2];
    while (result.size() > lower && turn(result[result.size() - 2], result.back(), point) <= 0)
      result.pop_back();
    result.push_back(point);
  }
  result.pop_back();
  if (result.size() < 3) result.clear();
  return result;
}

template<class T> bool has_pick(const std::vector<T> &list, const T &value) {
  return std::find(list.begin(), list.end(), value) != list.end();
}

} // namespace

PickFootprint pick_footprint(const Member &member, const Mat4 &owner_world, std::optional<float> floor) {
  const Vec3 size = member.half_extents;
  if (!member.enabled || member.shape != Shape::Box || !affine(member.local) || !affine(owner_world) ||
      !finite_bits(size.x) || !finite_bits(size.y) || !finite_bits(size.z) ||
      size.x <= 0 || size.y <= 0 || size.z <= 0 || (floor && !finite_bits(*floor))) return {};
  const Mat4 world = owner_world * member.local;
  if (!affine(world)) return {};
  const Vec3 a = world.column(0), b = world.column(1), c = world.column(2);
  const double determinant = double(a.x) * (double(b.y) * c.z - double(b.z) * c.y) -
                             double(a.y) * (double(b.x) * c.z - double(b.z) * c.x) +
                             double(a.z) * (double(b.x) * c.y - double(b.y) * c.x);
  if (determinant == 0) return {};
  std::array<Vec3, 8> corners;
  std::vector<Vec2> points;
  float top = -std::numeric_limits<float>::max();
  for (std::size_t i = 0; i < corners.size(); ++i) {
    const Vec3 p = world.point({i & 1 ? size.x : -size.x, i & 2 ? size.y : -size.y,
                                i & 4 ? size.z : -size.z});
    if (!finite_bits(p.x) || !finite_bits(p.y) || !finite_bits(p.z)) return {};
    if (!floor || p.y == *floor) points.push_back({p.x, p.z});
    top = std::max(top, p.y);
    corners[i] = p;
  }
  if (floor) {
    for (std::size_t i = 0; i < corners.size(); ++i) {
      for (std::size_t bit : {1u, 2u, 4u}) {
        if (i & bit) continue;
        const Vec3 p = corners[i], q = corners[i | bit];
        if ((p.y < *floor && q.y > *floor) || (q.y < *floor && p.y > *floor)) {
          const double t = (double(*floor) - p.y) / (double(q.y) - p.y);
          points.push_back({float(p.x + t * (double(q.x) - p.x)),
                            float(p.z + t * (double(q.z) - p.z))});
        }
      }
    }
  }
  return {footprint_hull(std::move(points)), top};
}

bool pick_intersects(const PickFootprint &footprint, Vec2 lo, Vec2 hi) {
  const auto &polygon = footprint.polygon;
  if (polygon.size() < 3 || !finite_bits(lo.x) || !finite_bits(lo.y) ||
      !finite_bits(hi.x) || !finite_bits(hi.y) || hi.x < lo.x || hi.y < lo.y) return false;
  const Vec2 rectangle[] = {lo, {lo.x, hi.y}, hi, {hi.x, lo.y}};
  Vec2 minimum = polygon.front(), maximum = minimum;
  for (std::size_t i = 0; i < polygon.size(); ++i) {
    const Vec2 start = polygon[i], end = polygon[(i + 1) % polygon.size()];
    minimum = {std::min(minimum.x, start.x), std::min(minimum.y, start.y)};
    maximum = {std::max(maximum.x, start.x), std::max(maximum.y, start.y)};
    if (std::all_of(std::begin(rectangle), std::end(rectangle),
                    [=](Vec2 point) { return turn(start, end, point) < 0; })) return false;
  }
  return lo.x <= maximum.x && hi.x >= minimum.x && lo.y <= maximum.y && hi.y >= minimum.y;
}

PickResult apply_pick_edit(Model &model, ProfileCatalog &profiles, PickEdit edit, GroupId source,
                           GroupId destination, const std::vector<MemberId> &members,
                           const std::string &label) {
  if (members.empty()) return {0, "Select volumes first"};
  const std::unordered_set<MemberId> chosen(members.begin(), members.end());
  std::size_t available = 0;
  for (const Member &member : model.members)
    if (member.id && member.enabled && chosen.count(member.id)) ++available;
  if (available != chosen.size()) return {0, "A selected volume is missing or disabled"};
  if (edit != PickEdit::Combine) {
    const Group *group = find_group(model, source);
    if (!group || group->locked) return {0, "Choose an unlocked source group"};
    const std::unordered_set<MemberId> existing(group->members.begin(), group->members.end());
    for (MemberId member : chosen)
      if (!existing.count(member)) return {0, "Select volumes in the source group"};
  }
  Model next = model;
  ProfileCatalog catalog = profiles;
  GroupCommand command;
  command.group = source;
  command.members = members;
  command.label = label;
  switch (edit) {
    case PickEdit::Combine: command.op = GroupOp::Create; break;
    case PickEdit::Split: command.op = GroupOp::Split; break;
    case PickEdit::Reassign: {
      if (!destination || destination == source)
        return {0, "Choose a different destination group"};
      command.op = GroupOp::Add;
      command.group = destination;
      const GroupResult added = apply_group_command(next, catalog, command);
      if (!added.error.empty()) return {0, added.error};
      command.op = GroupOp::Remove;
      command.group = source;
      break;
    }
  }
  const GroupResult result = apply_group_command(next, catalog, command);
  if (!result.error.empty()) return {0, result.error};
  if (!result.changed) return {0, "The group could not be edited"};
  model = std::move(next);
  profiles = std::move(catalog);
  return {edit == PickEdit::Reassign ? destination : result.group, {}};
}

void cancel_pick(PickState &state) {
  state.dragging = false;
}

namespace {

bool same_box(const Member &box, const BakedRoom &room) {
  return box.owner == room.owner &&
         std::equal(std::begin(box.local.m), std::end(box.local.m), std::begin(room.local.m)) &&
         box.half_extents.x == room.half_extents.x && box.half_extents.y == room.half_extents.y &&
         box.half_extents.z == room.half_extents.z;
}

void preview_rooms(PickState &state, const Scene &scene, const std::vector<OwnerId> &owners) {
  if (owners.empty()) {
    state.message = "Select baked Blockout objects to preview rooms";
    return;
  }
  std::size_t count = 0, skipped = 0;
  std::vector<std::string> diagnostics;
  const std::unordered_set<OwnerId> selected_owners(owners.begin(), owners.end());
  state.previews.erase(std::remove_if(state.previews.begin(), state.previews.end(),
      [&](const RoomPreview &room) { return selected_owners.count(room.key.owner) != 0; }), state.previews.end());
  state.rooms.erase(std::remove_if(state.rooms.begin(), state.rooms.end(),
      [&](const RoomPick &room) { return selected_owners.count(room.owner) != 0; }), state.rooms.end());
  for (OwnerId id : owners) {
    const GameObject *owner = scene.find(id);
    if (!owner) {
      diagnostics.push_back("Object " + std::to_string(id) + ": The selected owner is missing.");
      continue;
    }
    if (!owner->active_in_hierarchy()) {
      diagnostics.push_back(owner->name + ": The selected owner is inactive.");
      continue;
    }
    BakedRecovery recovery = recover_baked_rooms(*owner);
    skipped += recovery.skipped;
    if (!recovery.error.empty()) diagnostics.push_back(owner->name + ": " + recovery.error);
    for (const BakedRoom &room : recovery.rooms) {
      Member box;
      box.owner = room.owner;
      box.local = room.local;
      box.half_extents = room.half_extents;
      box.source_revision = recovery.revision;
      box.label = room.label;
      box.provenance = "room/" + std::to_string(room.owner) + "/" + std::to_string(room.source) + "/1";
      state.previews.push_back({{room.owner, room.source}, std::move(box)});
      ++count;
    }
  }
  state.message = "Recovered " + std::to_string(count) + " room previews";
  if (skipped) state.message += " | Skipped " + std::to_string(skipped) + " unsupported rooms";
  for (const auto &diagnostic : diagnostics) state.message += " | " + diagnostic;
}

const Member *existing_room(const Model &model, const Member &box) {
  for (const Member &member : model.members)
    if (member.shape == Shape::Box && member.owner == box.owner &&
        member.provenance == box.provenance) return &member;
  return nullptr;
}

std::string add_rooms(const Scene &scene, const PickState &state, Model &model,
                      std::vector<MemberId> &members) {
  if (state.rooms.empty()) return {};
  std::map<OwnerId, BakedRecovery> recovered;
  MemberId last = 0;
  for (const Member &member : model.members) last = std::max(last, member.id);
  for (const Group &group : model.groups)
    for (MemberId id : group.members) last = std::max(last, id);
  for (RoomPick key : state.rooms) {
    const auto preview = std::find_if(state.previews.begin(), state.previews.end(),
                                     [&](const RoomPreview &room) { return room.key == key; });
    const GameObject *owner = scene.find(key.owner);
    if (preview == state.previews.end() || !owner || !owner->active_in_hierarchy())
      return "A room preview was lost. Preview rooms again";
    auto entry = recovered.try_emplace(key.owner);
    if (entry.second) entry.first->second = recover_baked_rooms(*owner);
    const BakedRecovery &current = entry.first->second;
    const auto room = std::find_if(current.rooms.begin(), current.rooms.end(),
                                   [&](const BakedRoom &value) { return value.source == key.source; });
    if (room == current.rooms.end() || preview->box.source_revision != current.revision ||
        !same_box(preview->box, *room))
      return "A baked room changed. Preview rooms again";
    if (const Member *existing = existing_room(model, preview->box)) {
      if (!existing->enabled || !same_box(*existing, *room))
        return "The recovered region already has an edited or disabled volume";
      if (!has_pick(members, existing->id)) members.push_back(existing->id);
      continue;
    }
    if (last == std::numeric_limits<MemberId>::max()) return "No available volume member ID";
    Member box = preview->box;
    box.id = ++last;
    members.push_back(box.id);
    model.members.push_back(std::move(box));
  }
  return {};
}

bool pickable(const Scene &scene, const Member &member) {
  const GameObject *owner = scene.find(member.owner);
  return owner && owner->active_in_hierarchy() &&
         !pick_footprint(member, owner->world_matrix(), {}).polygon.empty();
}

void edit_selection(Editor &editor, PickState &state, PickEdit edit) {
  Scene &scene = editor.scene();
  EditorState &controls = editor_state(editor);
  if (!editor.volume_editable()) return;
  for (MemberId id : state.members) {
    const Member *member = find_member(scene.volume_groups, id);
    if (!member || !pickable(scene, *member)) {
      state.message = "A selected volume is missing, disabled or degenerate";
      return;
    }
  }
  if (edit != PickEdit::Combine && !state.rooms.empty()) {
    state.message = "Combine room previews before moving them between groups";
    return;
  }
  Model next = scene.volume_groups;
  ProfileCatalog profiles = scene.volume_profiles;
  auto members = state.members;
  state.message = add_rooms(scene, state, next, members);
  if (!state.message.empty()) return;
  const PickResult result = apply_pick_edit(next, profiles, edit, controls.active,
                                            state.destination, members, state.label);
  if (!result.group) {
    state.message = result.error;
    return;
  }
  scene.volume_groups = std::move(next);
  scene.volume_profiles = std::move(profiles);
  controls.active = result.group;
  state.members = std::move(members);
  state.rooms.clear();
  const char *action = edit == PickEdit::Combine ? "Combine volumes" :
                       edit == PickEdit::Split ? "Split volumes" : "Reassign volumes";
  state.message = action;
  editor.volume_commit(action);
}

struct MapRoom {
  MemberId id;
  RoomPick key;
  std::string label;
  PickFootprint footprint;
};

struct SelectedRooms {
  std::unordered_set<MemberId> members;
  std::set<std::pair<OwnerId, OwnerId>> rooms;

  explicit SelectedRooms(const PickState &state) : members(state.members.begin(), state.members.end()) {
    for (RoomPick key : state.rooms) rooms.emplace(key.owner, key.source);
  }

  bool contains(const MapRoom &room) const {
    return room.id ? members.count(room.id) != 0 : rooms.count({room.key.owner, room.key.source}) != 0;
  }
};
template<class T> void update_pick(std::vector<T> &list, const T &value, bool remove) {
  const auto entry = std::find(list.begin(), list.end(), value);
  if (remove && entry != list.end()) list.erase(entry);
  if (!remove && entry == list.end()) list.push_back(value);
}

void select_rooms(PickState &state, const std::vector<const MapRoom *> &hits, int mode) {
  if (mode == 0) {
    state.members.clear();
    state.rooms.clear();
  }
  for (const MapRoom *room : hits) {
    if (room->id) update_pick(state.members, room->id, mode == 2);
    else update_pick(state.rooms, room->key, mode == 2);
  }
}

std::vector<MapRoom> mapped_rooms(const Scene &scene, const EditorState &controls,
                                 const PickState &state, const std::vector<OwnerId> &owners) {
  std::vector<MapRoom> rooms;
  const SelectedRooms picked(state);
  const std::unordered_set<OwnerId> selected_owners(owners.begin(), owners.end());
  const std::optional<float> floor = controls.floor_filter ? std::optional<float>(controls.floor_y) : std::nullopt;
  auto append = [&](const Member &member, RoomPick key) {
    const GameObject *owner = scene.find(member.owner);
    if (!owner || !owner->active_in_hierarchy()) return;
    const auto label = (member.label.empty() ? "Volume " + std::to_string(member.id) : member.label) +
                       " / " + owner->name;
    MapRoom room{member.id, key, label, {}};
    if (!state.owner_only || selected_owners.count(member.owner))
      room.footprint = pick_footprint(member, owner->world_matrix(), floor);
    if (!room.footprint.polygon.empty() || picked.contains(room)) rooms.push_back(std::move(room));
  };
  std::set<std::pair<OwnerId, std::string_view>> existing;
  for (const Member &member : scene.volume_groups.members) {
    if (member.shape == Shape::Box && !member.provenance.empty())
      existing.emplace(member.owner, member.provenance);
    append(member, {});
  }
  for (const RoomPreview &room : state.previews)
    if (!existing.count({room.box.owner, room.box.provenance})) append(room.box, room.key);
  std::stable_sort(rooms.begin(), rooms.end(), [](const MapRoom &a, const MapRoom &b) {
    return a.footprint.top > b.footprint.top;
  });
  return rooms;
}

struct Projection {
  Recti area;
  double x, z, scale;

  Vec2 pixel(Vec2 point) const {
    return {float(area.x + area.w * 0.5 + (point.x - x) * scale),
            float(area.y + area.h * 0.5 - (point.y - z) * scale)};
  }
  Vec2 world(int screen_x, int screen_y) const {
    return {float(x + (screen_x - area.x - area.w * 0.5) / scale),
            float(z - (screen_y - area.y - area.h * 0.5) / scale)};
  }
};

std::optional<Projection> map_projection(Recti area, const std::vector<MapRoom> &rooms, int padding) {
  double xmin = std::numeric_limits<double>::infinity(), zmin = xmin;
  double xmax = -xmin, zmax = xmax;
  for (const auto &room : rooms) {
    for (Vec2 p : room.footprint.polygon) {
      xmin = std::min(xmin, double(p.x));
      zmin = std::min(zmin, double(p.y));
      xmax = std::max(xmax, double(p.x));
      zmax = std::max(zmax, double(p.y));
    }
  }
  if (xmin >= xmax || zmin >= zmax || area.w <= 2 * padding || area.h <= 2 * padding) return {};
  return Projection{area, (xmax + xmin) * 0.5, (zmax + zmin) * 0.5,
      std::min((area.w - 2.0 * padding) / (xmax - xmin), (area.h - 2.0 * padding) / (zmax - zmin))};
}

int selection_mode(const ui::Context &u, const PickState &state) {
  if (u.in.alt()) return 2;
  if (u.in.shift()) return 1;
  return state.mode;
}

void draw_map(ui::Context &u, Recti area, PickState &state, const std::vector<MapRoom> &rooms) {
  const ui::Id map = u.id("volume-pick-map");
  if (u.in.cancelled || u.in.key_pressed[platform::KEY_ESCAPE] ||
      (state.dragging && !u.is_active(map))) cancel_pick(state);
  if (!state.dragging && u.is_active(map)) u.clear_active();
  u.canvas.fill_rect(area, u.theme.canvas_bg);
  const auto projection = map_projection(area, rooms, u.px(10));
  if (!projection) {
    cancel_pick(state);
    if (u.is_active(map)) u.clear_active();
    u.label(area, "No room volumes in view", u.theme.text_dim, ui::Align::Center);
    return;
  }

  const bool hover = u.hovered(area);
  const Vec2 pointer = projection->world(u.in.mx, u.in.my);
  std::vector<const MapRoom *> under_pointer;
  if (hover) {
    for (const MapRoom &room : rooms)
      if (pick_intersects(room.footprint, pointer, pointer)) under_pointer.push_back(&room);
  }
  if (under_pointer.empty()) state.depth = 0;
  else {
    const std::size_t count = under_pointer.size();
    state.depth %= count;
    if (u.in.wheel_y > 0) state.depth = (state.depth + 1) % count;
    if (u.in.wheel_y < 0) state.depth = (state.depth + count - 1) % count;
  }
  if (hover && u.in.pressed[0] && !u.in.cancelled && !u.any_active()) {
    u.set_active(map);
    state.dragging = true;
    state.start_x = u.in.mx;
    state.start_y = u.in.my;
  }
  const int x = std::clamp(u.in.mx, area.x, area.x + area.w - 1);
  const int y = std::clamp(u.in.my, area.y, area.y + area.h - 1);
  const bool box = std::abs(x - state.start_x) >= u.px(4) || std::abs(y - state.start_y) >= u.px(4);
  if (state.dragging && u.in.released[0]) {
    std::vector<const MapRoom *> hits;
    if (box) {
      const Vec2 start = projection->world(state.start_x, state.start_y);
      const Vec2 finish = projection->world(x, y);
      const Vec2 lo{std::min(start.x, finish.x), std::min(start.y, finish.y)};
      const Vec2 hi{std::max(start.x, finish.x), std::max(start.y, finish.y)};
      for (const MapRoom &room : rooms)
        if (pick_intersects(room.footprint, lo, hi)) hits.push_back(&room);
    } else if (!under_pointer.empty()) {
      hits.push_back(under_pointer[state.depth]);
    }
    if (box || hover) select_rooms(state, hits, selection_mode(u, state));
    cancel_pick(state);
    u.clear_active();
  }

  u.canvas.push_clip(area);
  const SelectedRooms selection(state);
  const MapRoom *front = under_pointer.empty() ? nullptr : under_pointer[state.depth];
  for (auto room = rooms.rbegin(); room != rooms.rend(); ++room) {
    const auto &polygon = room->footprint.polygon;
    const bool current = &*room == front;
    const bool picked = selection.contains(*room);
    const uint32_t color = current ? u.theme.accent : picked ? u.theme.focus : u.theme.text_dim;
    if (picked && !polygon.empty()) {
      std::vector<Vec2> pixels;
      for (Vec2 point : polygon) pixels.push_back(projection->pixel(point));
      u.canvas.fill_polygon(pixels.data(), int(pixels.size()), u.theme.selection);
    }
    for (std::size_t i = 0; i < polygon.size(); ++i) {
      const Vec2 a = projection->pixel(polygon[i]), b = projection->pixel(polygon[(i + 1) % polygon.size()]);
      u.canvas.line(a.x, a.y, b.x, b.y, color, u.scale);
    }
  }
  if (state.dragging && box)
    u.canvas.rect_outline({std::min(x, state.start_x), std::min(y, state.start_y),
                           std::abs(x - state.start_x) + 1, std::abs(y - state.start_y) + 1}, u.theme.focus);
  if (front)
    u.label({area.x + u.px(4), area.y, area.w - u.px(8), u.row_h()},
            front->label + " (" + std::to_string(state.depth + 1) + "/" +
            std::to_string(under_pointer.size()) + ")");
  u.canvas.pop_clip();
}

Recti column(Recti row, int index, int count) {
  int x = row.w * index / count;
  return {row.x + x, row.y, row.w * (index + 1) / count - x, row.h};
}

void group_actions(Editor &editor, ui::Context &u, ui::Layout &layout, PickState &state) {
  const Model &model = editor.scene().volume_groups;
  const GroupId active = editor_state(editor).active;
  const Group *source = find_group(model, active);
  u.text_field(u.id("volume-pick-label"), layout.row(), state.label, nullptr, "New group label");
  u.label(layout.row(), source ? "Source: " + source->label : "Select a source in Browser to move volumes");
  std::vector<GroupId> destinations{0};
  std::vector<std::string> labels{"Choose destination"};
  for (const Group &group : model.groups) {
    if (group.id == active || group.locked) continue;
    destinations.push_back(group.id);
    labels.push_back(group.label);
  }
  std::vector<const char *> choices;
  for (const auto &label : labels) choices.push_back(label.c_str());
  const auto selected = std::find(destinations.begin(), destinations.end(), state.destination);
  int choice = selected == destinations.end() ? 0 : int(selected - destinations.begin());
  u.combo(u.id("volume-pick-dest"), layout.row(), choice, choices.data(), int(choices.size()));
  state.destination = destinations[choice];
  const Recti row = layout.row();
  if (u.button(column(row, 0, 3), "Combine")) edit_selection(editor, state, PickEdit::Combine);
  if (u.button(column(row, 1, 3), "Split")) edit_selection(editor, state, PickEdit::Split);
  if (u.button(column(row, 2, 3), "Reassign")) edit_selection(editor, state, PickEdit::Reassign);
}

} // namespace

void draw_pick(Editor &editor, ui::Context &u, Recti area, PickState &state) {
  Scene &scene = editor.scene();
  if (state.scene != &scene || (state.scene_serial && state.scene_serial != scene.serial))
    state = {};
  state.scene = &scene;
  state.scene_serial = scene.serial;
  const ui::Id map = u.id("volume-pick-map");
  if (!editor.volume_editable()) {
    cancel_pick(state);
    if (u.is_active(map)) u.clear_active();
    u.label(area, "Volume editing is unavailable", u.theme.text_dim);
    return;
  }
  EditorState &controls = editor_state(editor);
  const auto &owners = editor.volume_selection();
  const int row_h = u.row_h();
  ui::Layout layout{area, area.y, 0, row_h, u.px(2)};
  u.canvas.push_clip(area);
  const Recti tools = layout.row();
  if (u.button(column(tools, 0, 2), "Select Volumes on Selected Meshes", state.owner_only)) {
    state.owner_only = !state.owner_only;
    cancel_pick(state);
  }
  if (u.button(column(tools, 1, 2), "Preview Baked Rooms")) preview_rooms(state, scene, owners);
  const Recti filters = layout.row();
  const char *modes[] = {"Replace", "Add", "Subtract"};
  u.combo(u.id("volume-pick-mode"), column(filters, 0, 3), state.mode, modes, 3);
  if (u.button(column(filters, 1, 3), "Floor Slice", controls.floor_filter))
    controls.floor_filter = !controls.floor_filter;
  if (controls.floor_filter)
    u.float_field(u.id("volume-pick-floor"), column(filters, 2, 3), controls.floor_y,
                  0.1f, -1e20f, 1e20f, "%.2f", ui::NumberUnit::Metres);
  u.label(layout.row(), "Click a room or drag a box. Scroll to cycle depth.");
  const Recti footer{area.x, area.y + area.h - row_h, area.w, row_h};
  const int row_step = row_h + layout.spacing;
  const int remaining = footer.y - layout.y - 5 * row_step;
  if (remaining < row_step * 3) {
    cancel_pick(state);
    if (u.is_active(map)) u.clear_active();
    u.label(layout.row(), "Enlarge the Volume Groups panel to pick rooms", u.theme.text_dim);
    u.canvas.pop_clip();
    return;
  }
  const auto rooms = mapped_rooms(scene, controls, state, owners);
  const int list_rows = std::max(1, (remaining / row_step - 2) / 3);
  draw_map(u, layout.row(remaining - (list_rows + 1) * row_step), state, rooms);
  const int pages = std::max(1, int((rooms.size() + list_rows - 1) / list_rows));
  state.page = std::clamp(state.page, 0, pages - 1);
  const Recti pagination = layout.row();
  if (u.button(column(pagination, 0, 3), "Previous") && state.page > 0) --state.page;
  if (u.button(column(pagination, 2, 3), "Next") && state.page + 1 < pages) ++state.page;
  u.label(column(pagination, 1, 3), std::to_string(state.page + 1) + " / " + std::to_string(pages),
          u.theme.text_dim, ui::Align::Center);
  const SelectedRooms selection(state);
  for (int i = 0; i < list_rows; ++i) {
    const std::size_t index = std::size_t(state.page) * list_rows + i;
    const Recti row = layout.row();
    if (index >= rooms.size()) continue;
    const MapRoom &room = rooms[index];
    u.push_id(u.id(uint64_t(index)));
    if (u.button(row, room.label, selection.contains(room)))
      select_rooms(state, {&room}, selection_mode(u, state));
    u.pop_id();
  }
  group_actions(editor, u, layout, state);
  std::string status = std::to_string(state.members.size() + state.rooms.size()) + " selected";
  if (!state.message.empty()) status += "  |  " + state.message;
  u.label(footer, status);
  if (!state.message.empty()) {
    u.note_widget(footer);
    u.tooltip(status);
  }
  u.canvas.pop_clip();
}

} // namespace bl::vg124
