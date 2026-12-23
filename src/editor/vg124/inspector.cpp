// SPDX-License-Identifier: GPL-2.0-or-later
#include "inspector.h"
#include "commands.h"
#include "../editor.h"
#include "../../../extern/fast_float/fast_float.h"

#include <algorithm>
#include <charconv>
#include <limits>
#include <locale>
#include <optional>
#include <sstream>
#include <set>
#include <type_traits>

namespace bl::vg124 {
namespace {
using Op = InspectorOp;

template <class T> bool read_value(const std::string &s, T &v) {
  const char *end = s.data() + s.size();
  auto parsed = [&] {
    if constexpr (std::is_integral_v<T>) return std::from_chars(s.data(), end, v);
    else return fast_float::from_chars(s.data(), end, v);
  }();
  return parsed.ec == std::errc{} && parsed.ptr == end;
}
bool read_value(const std::string &s, bool &v) {
  if (s != "true" && s != "false") return false;
  v = s == "true";
  return true;
}
bool read_value(const std::string &s, std::string &v) {
  v = s;
  return true;
}

template <class T> std::string display(T v) {
  if constexpr (std::is_integral_v<T>) return std::to_string(v);
  std::ostringstream stream;
  stream.imbue(std::locale::classic());
  stream.precision(std::numeric_limits<T>::max_digits10);
  stream << v;
  return stream.str();
}
std::string display(bool v) { return v ? "true" : "false"; }
std::string display(const std::string &v) { return v; }

template <class F> void settings(F visit) {
  visit("Priority", &Group::priority);
  visit("Weight", &Group::weight);
  visit("Blend (m)", &Group::blend_distance);
  visit("Transition (s)", &Group::transition_seconds);
  visit("Layer mask", &Group::layer_mask);
  visit("Enabled", &Group::enabled);
  visit("Actors", &Group::actors);
  visit("Cameras", &Group::cameras);
  visit("Listeners", &Group::listeners);
}

bool attached(const Group &g, const std::string &key) {
  return std::find(g.profile_keys.begin(), g.profile_keys.end(), key) != g.profile_keys.end();
}

Profile *lookup(ProfileCatalog &c, const std::string &key) {
  for (auto &p : c.profiles)
    if (std::to_string(p.id) == key) return &p;
  return nullptr;
}

// Unresolved references reserve their IDs too. Never silently bind an imported group.
std::string create_profile(const Model &m, ProfileCatalog &c, const std::string &purpose) {
  std::set<Id> used;
  for (const auto &p : c.profiles)
    used.insert(p.id);
  for (const auto &g : m.groups)
    for (const auto &key : g.profile_keys) {
      Id id;
      if (parse_id(key, id)) used.insert(id);
    }
  for (const auto &row : c.bindings)
    for (const auto &entry : row.second)
      used.insert(entry.second.profile_id);
  Id id = 1;
  while (used.count(id))
    ++id;
  for (const auto &spec : profile_purposes()) {
    if (spec.name != purpose) continue;
    c.profiles.push_back({id, purpose + " " + std::to_string(id), purpose, 1, {}, {}});
    return std::to_string(id);
  }
  return {};
}

std::string change_profile(Group &g, ProfileCatalog &c, const InspectorEdit &e) {
  auto &keys = g.profile_keys;
  auto it = std::find(keys.begin(), keys.end(), e.key);
  if (e.op == Op::Detach) {
    if (it == keys.end()) return "Preset is not attached";
    keys.erase(it);
    auto row = c.bindings.find(g.id);
    if (row != c.bindings.end()) row->second.erase(e.key);
    return {};
  }
  auto *p = lookup(c, e.key);
  if (!p) return "Missing preset";
  if (e.op == Op::Attach || e.op == Op::Create) {
    if (it == keys.end()) keys.push_back(e.key);
    return {};
  }
  if (it == keys.end()) return "Attach the preset to every selected group first";
  if (e.op == Op::Reset) {
    auto row = c.bindings.find(g.id);
    if (row != c.bindings.end()) {
      auto binding = row->second.find(e.key);
      if (binding != row->second.end()) binding->second.overrides.clear();
    }
    return {};
  }
  if (e.op == Op::Shared && !e.confirmed) return "Confirm shared changes first";
  if (e.op == Op::Shared && e.field == "@label") {
    p->label = e.value;
    return {};
  }
  if (e.op == Op::Shared && e.field == "@key") {
    p->key = e.value;
    return {};
  }
  auto effective = resolve_binding(c, g.id, e.key, ProfileTarget::Blendity);
  auto field = effective.profile.fields.find(e.field);
  if (field == effective.profile.fields.end() ||
      !std::visit([&](auto &v) { return read_value(e.value, v); }, field->second))
    return "Invalid parameter";
  if (e.op == Op::Shared)
    p->fields[e.field] = field->second;
  else if (e.op == Op::Override) {
    auto &binding = c.bindings[g.id][e.key];
    binding.profile_id = p->id;
    binding.overrides[e.field] = field->second;
  } else
    return "Unknown operation";
  return {};
}
} // namespace

std::string inspect_edit(Model &model, ProfileCatalog &catalog, const std::vector<GroupId> &ids,
                         const InspectorEdit &input) {
  std::set<GroupId> selected(ids.begin(), ids.end());
  if (selected.empty() || selected.size() != ids.size() || !valid_model(model) || !valid_catalog(catalog))
    return "Invalid selection or scene";
  for (auto id : ids) {
    auto *g = find_group(model, id);
    if (!g || g->locked) return "Missing or locked group";
  }
  auto m = model;
  auto c = catalog;
  auto e = input;
  if (e.op == Op::Create) e.key = create_profile(m, c, e.value);
  if (e.op == Op::Shared)
    for (const auto &g : m.groups)
      if (g.locked && attached(g, e.key)) return "A locked group uses this preset";
  bool membership_changed = false;
  for (auto id : ids) {
    if (e.op == Op::Add || e.op == Op::Remove) {
      GroupCommand cmd;
      cmd.op = e.op == Op::Add ? GroupOp::Add : GroupOp::Remove;
      cmd.group = id;
      MemberId member;
      if (!parse_id(e.value, member)) return "Invalid member ID";
      cmd.members.push_back(member);
      auto result = apply_group_command(m, c, cmd);
      if (!result.error.empty()) return result.error;
      membership_changed |= result.changed;
      continue;
    }
    auto &g = *std::find_if(m.groups.begin(), m.groups.end(), [id](const Group &item) { return item.id == id; });
    if (e.op == Op::Setting) {
      bool ok = false;
      settings([&](const char *name, auto member) {
        if (e.field == name) ok = read_value(e.value, g.*member);
      });
      if (!ok) return "Invalid setting";
    } else {
      auto error = change_profile(g, c, e);
      if (!error.empty()) return error;
    }
  }
  if ((e.op == Op::Add || e.op == Op::Remove) && !membership_changed) return "Membership unchanged";
  m.revision = model.revision + 1;
  if (!m.revision || !valid_model(m) || !valid_catalog(c)) return "Invalid or out-of-range value";
  model = std::move(m);
  catalog = std::move(c);
  return {};
}

namespace {
struct Panel {
  ui::Context &u;
  Recti area;
  InspectorState &s;
  int y;
  std::optional<InspectorEdit> pending;

  Recti row() {
    Recti r{area.x, y, area.w - u.px(14), u.row_h()};
    y += r.h + u.px(3);
    return r;
  }

  void input(Op op, const std::string &name, std::string value, bool mixed = false, bool flag = false) {
    auto r = row();
    int split = r.w / 2;
    const std::string label = name == "@key"       ? "Mapping key"
                              : name == "@label"   ? "Name"
                              : name == "cooldown" ? "Cooldown (s)"
                                                   : name;
    u.label({r.x, r.y, split, r.h}, label);
    r.x += split;
    r.w -= split;
    bool commit = false;
    u.push_id(name.c_str());
    if (flag) {
      commit = u.button(r, mixed ? "Mixed" : value);
      value = mixed || value == "false" ? "true" : "false";
    } else {
      if (mixed) value.clear();
      const auto original = value;
      u.text_field(u.id("value"), r, value, &commit, mixed ? "Mixed" : "");
      // Blur commits even an untouched buffer. Never turn that into a local override.
      if (original == value) commit = false;
    }
    u.pop_id();

    if (commit) pending = InspectorEdit{op, name, value, s.key, s.shared};
  }

  void preview(const ProfileCatalog &c, const Group &g) {
    static const char *targets[] = {"Blendity", "Unity", "Godot", "Unreal", "Blender"};
    int target = static_cast<int>(s.target);
    if (u.combo(u.id("engine"), row(), target, targets, 5)) s.target = static_cast<ProfileTarget>(target);
    auto effective = resolve_binding(c, g.id, s.key, s.target);
    static const char *status[] = {"Eligible",
                                   "Disabled",
                                   "Missing preset",
                                   "Invalid binding",
                                   "Unsupported target or version",
                                   "Missing asset or handler key"};
    if (effective.status == BindingStatus::Unbound && !effective.profile.key.empty())
      u.label(row(), "Local mapping unverified");
    else
      u.label(row(), status[static_cast<int>(effective.status)]);
    if (u.button(row(), "Detach and clear overrides")) pending = InspectorEdit{Op::Detach, {}, {}, s.key};
    if (!effective.profile.id) return;
    u.label(row(), "Preview / " + g.label + " / " + effective.profile.purpose);
    u.label(row(), "Mapping key / " + effective.profile.key);
    for (const auto &[name, v] : effective.profile.fields)
      u.label(row(), name + " = " + std::visit([](auto &x) { return display(x); }, v));
    bool has_overrides = false;
    std::vector<ResolvedBinding> others;
    for (auto id : s.selection) {
      const auto row_it = c.bindings.find(id);
      if (row_it != c.bindings.end()) {
        auto entry = row_it->second.find(s.key);
        if (entry != row_it->second.end() && !entry->second.overrides.empty()) has_overrides = true;
      }
      if (id != g.id) others.push_back(resolve_binding(c, id, s.key, s.target));
    }
    if (has_overrides && u.button(row(), "Reset local overrides"))
      pending = InspectorEdit{Op::Reset, {}, {}, s.key};
    u.label(row(), "Shared edits affect all linked groups");
    if (u.button(row(), s.shared ? "Finish shared edits" : "Edit shared preset", s.shared)) s.shared = !s.shared;
    u.push_id(s.shared ? "shared" : "local");
    auto base = resolve_binding(c.profiles, Binding{effective.profile.id, true, {}}, s.target);
    if (s.shared) {
      u.label(row(), "Shared name and engine mapping key");
      input(Op::Shared, "@label", base.profile.label);
      input(Op::Shared, "@key", base.profile.key);
    } else
      u.label(row(), "Local overrides for selection");
    const auto &fields = s.shared ? base.profile.fields : effective.profile.fields;
    for (const auto &[name, v] : fields) {
      bool mixed = false;
      if (!s.shared && s.selection.size() > 1) {
        for (const auto &other : others) {
          auto f = other.profile.fields.find(name);
          if (f == other.profile.fields.end() || f->second != v) {
            mixed = true;
            break;
          }
        }
      }
      input(s.shared ? Op::Shared : Op::Override, name, std::visit([](auto &x) { return display(x); }, v), mixed,
            std::holds_alternative<bool>(v));
    }
    u.pop_id();
  }

  void profiles(const Model &m, const ProfileCatalog &c, const Group &g) {
    if (u.button(row(), "Profile library", s.library)) s.library = !s.library;
    if (s.library) {
      for (auto &p : c.profiles) {
        auto key = display(p.id);
        const bool linked = std::all_of(s.selection.begin(), s.selection.end(), [&](GroupId id) {
          auto group = find_group(m, id);
          return group && attached(*group, key);
        });
        if (linked) continue;
        if (u.button(row(), "Attach #" + key + " " + p.label + " / " + p.purpose))
          pending = InspectorEdit{Op::Attach, {}, {}, key};
      }
      for (auto &type : profile_purposes())
        if (u.button(row(), "New " + type.name)) pending = InspectorEdit{Op::Create, {}, type.name, {}};
    }
    if (!attached(g, s.key)) {
      s.key = g.profile_keys.empty() ? "" : g.profile_keys.front();
      s.shared = false;
    }
    for (auto &key : g.profile_keys) {
      auto p = resolve_binding(c, g.id, key, s.target);
      if (u.button(row(), "#" + key + " " + (p.profile.id ? p.profile.label : "Missing or invalid"),
                   key == s.key)) {
        s.key = key;
        s.shared = false;
      }
    }
    if (s.key.empty()) return;
    u.push_id(s.key.c_str());
    preview(c, g);
    u.pop_id();
  }

  void groups(const Model &m, const Group &g) {
    if (u.button(row(), "Edit together (" + display(s.selection.size()) + ")", s.picking)) s.picking = !s.picking;
    if (s.picking) {
      for (const auto &item : m.groups) {
        if (item.id == g.id) continue;
        auto it = std::find(s.selection.begin(), s.selection.end(), item.id);
        if (!u.button(row(), "#" + display(item.id) + " " + item.label, it != s.selection.end())) continue;
        if (it == s.selection.end())
          s.selection.push_back(item.id);
        else
          s.selection.erase(it);
        s.shared = false;
      }
    }
    settings([&](const char *name, auto member) {
      bool mixed = false;
      for (auto id : s.selection) {
        auto other = find_group(m, id);
        if (!other || other->*member != g.*member) mixed = true;
      }
      input(Op::Setting, name, display(g.*member), mixed, std::is_same_v<decltype(g.*member), const bool &>);
    });
    u.label(row(), "Members / " + g.label);
    input(Op::Add, "Add by ID", "");
    for (auto id : g.members) {
      auto member = find_member(m, id);
      if (u.button(row(), "Remove #" + display(id) + " " + (member ? member->label : "Missing")))
        pending = InspectorEdit{Op::Remove, {}, display(id), {}};
    }
  }
};
} // namespace

void draw_inspector(Editor &editor, ui::Context &u, Recti area, InspectorState &s, GroupId active) {
  if (area.w <= u.px(24) || area.h <= 0) return;
  auto &m = editor.scene().volume_groups;
  auto &c = editor.scene().volume_profiles;
  auto g = find_group(m, active);
  if (!g) {
    u.label(area, "Select a volume group");
    s = {};
    return;
  }
  if (s.anchor != active) {
    s = {};
    s.anchor = active;
    s.selection = {active};
  }
  if (s.revision != editor.volume_revision() || s.model_revision != m.revision) {
    s.shared = false;
    s.selection = {active};
    s.revision = editor.volume_revision();
    s.model_revision = m.revision;
  }
  u.push_id("volume_inspector");
  u.push_id(active);
  int top = area.y - u.begin_scroll(u.id("body"), area, s.height);
  Panel panel{u, area, s, top, {}};
  u.push_id(s.revision);
  u.push_id(s.model_revision);
  u.label(panel.row(), g->label + (g->locked ? " (locked)" : ""));
  if (!s.message.empty()) {
    u.label(panel.row(), s.message);
    u.tooltip(s.message);
  }
  panel.groups(m, *g);
  panel.profiles(m, c, *g);
  s.height = panel.y - top;
  u.pop_id();
  u.pop_id();
  u.end_scroll();
  u.pop_id();
  u.pop_id();
  if (!panel.pending) return;
  auto &edit = *panel.pending;
  s.message = editor.volume_editable() ? inspect_edit(m, c, s.selection, edit) : "Editing unavailable";
  if (!s.message.empty()) {
    s.height = 0; // Bring the diagnostic at the top back into view.
    return;
  }
  if (edit.op == Op::Create || edit.op == Op::Attach) {
    s.key = edit.op == Op::Create ? display(c.profiles.back().id) : edit.key;
    s.shared = s.library = false;
  }
  editor.volume_commit("Edit volume group");
  s.revision = editor.volume_revision();
  s.model_revision = editor.scene().volume_groups.revision;
}
} // namespace bl::vg124
