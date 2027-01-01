// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "blockout_preview_view.h"
#include "ui.h"
#include "../core/core.h"
#include "../core/net.h"
#include "../core/project_files.h"
#include "../scene/blockout_extract.h"
#include "../scene/blockout_pair.h"
#include "../scene/blockout_protection.h"
#include "../scene/blockout_sections.h"
#include "../scene/material.h"
#include <algorithm>
#include <map>

namespace bl::blockout_history {
using Pair = blockout_pair::Pair;

struct Modes {
  int history = 0, diagnostics = 0;
  std::string root, raw;
  bool valid = true;
};
inline std::string folder(const std::string &root) { return fs::join(root, ".blendity-seams"); }

inline Modes &modes(const std::string &root) {
  static thread_local Modes cached;
  if (cached.root == root) return cached;
  cached = {};
  cached.root = root;
  if (root.empty() || !fs::exists(folder(root))) return cached;
  auto &raw = cached.raw;
  cached.valid = project_files::read_artist_settings(folder(root), raw);
  if (raw.empty()) return cached;
  if (raw.size() != 2 || raw.find_first_not_of("012") != std::string::npos) cached.valid = false;
  else cached.history = raw[0] - '0', cached.diagnostics = raw[1] - '0';
  return cached;
}

inline int diagnostics(const std::string &root) { return modes(root).diagnostics; }

inline bool set_modes(const std::string &root, int history, int diagnostic) {
  auto &cfg = modes(root);
  if (root.empty() || !cfg.valid || history < 0 || history > 2 || diagnostic < 0 || diagnostic > 2) return false;
  const auto raw = std::to_string(history) + std::to_string(diagnostic);
  if (!fs::make_dirs(folder(root)) || !project_files::save_artist_settings(folder(root), cfg.raw, raw)) return false;
  cfg.history = history;
  cfg.diagnostics = diagnostic;
  cfg.raw = raw;
  return true;
}

inline void preferences(ui::Context &u, const std::string &root) {
  static bool open = false;
  if (!u.foldout(u.popup_row(), "Blockout seams and geometry history", open)) return;
  const auto &cfg = modes(root);
  if (root.empty() || !cfg.valid) return u.label(u.popup_row(), "Project preferences are unavailable.");
  const char *history[] = {"Backups and checkpoints", "Automatic backups only", "Manual checkpoints only"};
  const char *diagnostic[] = {"Adaptive", "Continuous", "Manual"};
  auto combo = [&](const char *caption, int &value, const char **items) {
    auto r = u.popup_row(u.row_h() + u.px(4));
    const int width = u.px(150);
    u.label({r.x + u.px(12), r.y, width, r.h}, caption);
    return u.combo(u.id(caption), {r.x + width, r.y, r.w - width, r.h}, value, items, 3);
  };
  int h = cfg.history, d = cfg.diagnostics;
  bool changed = combo("Geometry history", h, history);
  if ((combo("Seam checks", d, diagnostic) || changed) && !set_modes(root, h, d))
    Log::warn("Could not save Blockout preferences. Check project write access.");
}

inline std::string location(const std::string &root, const Scene &scene, Pair pair) {
  if (root.empty() || scene.path.empty() || !pair.source || !pair.mesh) return {};
  const auto key = net::sha256(scene.path).substr(0, 20) + "-" + std::to_string(pair.source->id) + "-" +
                   std::to_string(pair.mesh->id);
  return fs::join(folder(root), key);
}

// Keep the source subtree and its paired mesh with their original IDs. Ancestor
// shells retain parent identity without bringing unrelated rooms into the file.
inline std::map<uint64_t, GameObject *> members(Pair pair) {
  std::map<uint64_t, GameObject *> result;
  std::vector<GameObject *> stack{pair.source};
  while (!stack.empty()) {
    auto *g = stack.back();
    stack.pop_back();
    if (g != pair.source && (g->get<Blockout>() || g->blockout_peer || g->mesh_filter())) continue;
    result.emplace(g->id, g);
    stack.insert(stack.end(), g->children.begin(), g->children.end());
  }
  result.emplace(pair.mesh->id, pair.mesh);
  return result;
}

inline std::string snapshot(Pair pair) {
  auto objects = members(pair);
  Scene version;
  for (auto *g : {pair.source, pair.mesh})
    for (auto *p = g->parent; p; p = p->parent) objects.emplace(p->id, p);
  for (const auto &[id, g] : objects) {
    version.reserve_owner_floor(id);
    auto *dst = version.create(g->name);
    if (dst->id != id) return {};
    dst->set_local(g->local());
    dst->active = g->active;
    dst->blockout_peer = g->blockout_peer;
    if (g != pair.source && g->get<Blockout>()) dst->add<Blockout>();
    if (g == pair.mesh || g == pair.source || g->get<BlockoutPiece>() || g->get<BlockoutLeaf>() || g->get<BlockoutSection>())
      for (auto &c : g->components) dst->add_component(c->clone());
  }
  for (const auto &[id, g] : objects)
    for (auto *child : g->children)
      if (auto *dst = version.find(child->id)) version.set_parent(dst, version.find(id), -1, false);
  return save_scene_text(version, true);
}

struct View {
  std::string dir, title, message, digest;
  std::vector<std::string> files;
  bool open = false, refresh = true;
  int selected = 0;
  uint64_t serial = 0;
  std::unique_ptr<Scene> preview;
};
inline View &view() {
  static thread_local View state;
  return state;
}

inline bool store(const std::string &root, const Scene &scene, Pair pair, bool automatic, const std::string &name) {
  auto path = location(root, scene, pair);
  if (path.empty() || !pair.mesh->mesh_filter()->mesh) return false;
  const auto &cfg = modes(root);
  if (!cfg.valid || cfg.history == (automatic ? 2 : 1)) return false;
  const auto dir = fs::join(path, automatic ? "backups" : "checkpoints");
  std::string error;
  auto data = snapshot(pair);
  if (data.empty() || !fs::make_dirs(dir)) return false;
  // Use the same durable publication and separate rolling retention as project recovery.
  if (!project_files::checkpoint(dir, name, net::sha256(data) + "\n" + data, error)) return false;
  if (view().dir == path) view().refresh = true;
  return true;
}

inline bool backup(const std::string &root, const Scene &scene, const GameObject &member) {
  if (scene.path.empty() || root.empty() || modes(root).history == 2) return true;
  if (store(root, scene, blockout_pair::resolve(scene, member), true, "Automatic")) return true;
  Log::warn("Blockout backup failed. Check project write access. Previous versions are unchanged.");
  return false;
}

inline bool same_slots(const std::vector<MaterialPtr> &a, const std::vector<MaterialPtr> &b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i) {
    if (a[i] == b[i]) continue;
    if (!a[i] || !b[i] || a[i]->version != b[i]->version || a[i]->asset_path != b[i]->asset_path ||
        a[i]->live_link_id != b[i]->live_link_id) return false;
  }
  return true;
}

inline uint64_t source_key(const GameObject &source) {
  uint64_t key = 0;
  std::vector<const GameObject *> pending{&source};
  while (!pending.empty()) {
    auto *g = pending.back();
    pending.pop_back();
    if (g != &source && (g->get<Blockout>() || g->blockout_peer || g->mesh_filter())) continue;
    key = seam::mix(key, g->id);
    key = seam::mix(key, g->active);
    key = seam::mix(key, g->parent ? g->parent->id : 0);
    const auto &t = g->local();
    key = seam::mix(key, seam::position(t.position));
    key = seam::mix(key, seam::position(t.scale));
    key = seam::mix(key, seam::position({t.rotation.x, t.rotation.y, t.rotation.z}));
    key = seam::mix(key, seam::position({t.rotation.w, 0, 0}));
    for (auto &c : g->components) {
      if (c->is_modifier() || c.get() == g->get<BlockoutPiece>() || c.get() == g->get<BlockoutLeaf>() ||
          c.get() == g->get<Blockout>()) key = seam::mix(key, hash_component(*c));
      if (auto *section = dynamic_cast<BlockoutSection *>(c.get())) {
        BlockoutSection values = *section;
        values.materials.clear();  // Undo snapshots hold separate material copies.
        key = seam::mix(key, hash_component(values));
      }
    }
    pending.insert(pending.end(), g->children.begin(), g->children.end());
  }
  return key;
}

inline void before_edit(const std::string &root, const Scene &before, const GameObject &g, const Scene &after) {
  if (before.path.empty() || root.empty() || modes(root).history == 2) return;
  auto pair = blockout_pair::resolve(before, g);
  if (pair.mesh != &g) return;
  auto *next = after.find(g.id);
  auto *src = after.find(pair.source->id);
  auto changed = [](GameObject *a, GameObject *b) {
    if (!b || a->blockout_peer != b->blockout_peer) return true;
    auto *mf = a->mesh_filter();
    if (mf && (!b->mesh_filter() || mf->mesh != b->mesh_filter()->mesh)) return true;
    auto *mr = a->mesh_renderer();
    return mr && (!b->mesh_renderer() || !same_slots(mr->materials, b->mesh_renderer()->materials));
  };
  if (changed(pair.mesh, next) || changed(pair.source, src) || source_key(*pair.source) != source_key(*src))
    backup(root, before, g);
}


inline void listing(View &v) {
  v.files.clear();
  if (!v.dir.empty()) {
    for (auto kind : {"checkpoints", "backups"}) {
      auto paths = project_files::history(fs::join(v.dir, kind));
      v.files.insert(v.files.end(), paths.begin(), paths.end());
    }
    std::sort(v.files.begin(), v.files.end(), [](const std::string &a, const std::string &b) {
      return fs::filename(a) > fs::filename(b);
    });
  }
  v.selected = 0;
  v.refresh = false;
}

inline View &session(const std::string &root, const Scene &scene, Pair pair) {
  auto &v = view();
  auto path = location(root, scene, pair);
  if (path != v.dir || v.serial != scene.serial) {
    v = {};
    v.serial = scene.serial;
    v.dir = path;
  }
  return v;
}

inline bool geometry_component(const Component &c) {
  if (c.is_modifier()) return true;
  const std::string type = c.type_name();
  return type == Blockout::kName || type == BlockoutPiece::kName || type == BlockoutLeaf::kName || type == BlockoutSection::kName ||
         type == MeshFilter::kName || type == MeshRenderer::kName || type == seam::Protection::kName;
}

inline bool apply_member(GameObject &dst, GameObject &from, std::string &error) {
  auto parent = [](GameObject &g) { return g.parent ? g.parent->id : 0; };
  if (parent(dst) != parent(from) || dst.blockout_peer != from.blockout_peer ||
      bool(dst.get<BlockoutPiece>()) != bool(from.get<BlockoutPiece>()) ||
      bool(dst.get<BlockoutSection>()) != bool(from.get<BlockoutSection>()) ||
      bool(dst.get<Blockout>()) != bool(from.get<Blockout>()) ||
      bool(dst.get<BlockoutLeaf>()) != bool(from.get<BlockoutLeaf>()))
    return error = dst.name + " changed hierarchy or type. Check the linked pieces.", false;
  if (auto *r = from.mesh_renderer()) {
    for (auto &m : r->materials)
      if (m && !m->asset_path.empty() && !fs::exists(resolve_asset_path(m->asset_path)))
        return error = "Reconnect missing material " + m->asset_path + " before restoring.", false;
  }
  std::vector<Component *> old;
  for (auto &c : dst.components) if (geometry_component(*c)) old.push_back(c.get());
  for (auto *c : old) dst.remove_component(c);
  for (auto &c : from.components) if (geometry_component(*c)) dst.add_component(c->clone());
  dst.set_local(from.local());
  dst.active = from.active;
  return true;
}

inline bool fit_pair(Pair target, std::string &message) {
  auto *owner = target.source->get<Blockout>() ? target.source : blockout_of_piece(*target.source);
  if (!owner) return message = "Reconnect the original Blockout first.", false;
  owner->get<Blockout>()->state.hash_valid = false;
  std::string error;
  if (rebuild_blockout_preview(*owner, error)) return true;
  // Only the selected pair can receive proposed changes. Conflicts in an
  // adjoining room require a separate review before this version can apply.
  auto *p = target.mesh->get<seam::Protection>();
  if (!p || !p->review.p || !p->review.p->proposal) return message = error, false;
  const auto reason = p->review.p->reason;
  p->review.p->approved = true;
  if (!rebuild_blockout_preview(*owner, error)) return message = error, false;
  message = reason + " Review the fitted boundary before restoring.";
  return true;
}

inline std::unique_ptr<Scene> candidate(const Scene &scene, Pair pair, const std::string &path, std::string &message) {
  std::string bytes;
  Scene saved;
  if (!pair.source || !fs::read_file(path, bytes) || bytes.size() < 66 || bytes[64] != '\n' ||
      bytes.substr(0, 64) != net::sha256(bytes.substr(65)) || !load_scene_text(bytes.substr(65), saved, message)) {
    message = "This version is missing or damaged. Choose another version.";
    return {};
  }
  auto *src = saved.find(pair.source->id);
  auto old = src ? blockout_pair::resolve(saved, *src) : Pair{};
  if (!old.mesh || old.mesh->id != pair.mesh->id || !old.mesh->mesh_filter()->mesh ||
      !seam::readable(*old.mesh->mesh_filter()->mesh)) {
    message = "This version has a broken mesh link.";
    return {};
  }
  auto copy = scene.clone();
  Pair dest{copy->find(pair.source->id), copy->find(pair.mesh->id)};
  auto live = members(dest), stored = members(old);
  if (live.size() != stored.size()) {
    message = "The set of linked pieces changed. Keep the current geometry or choose a matching version.";
    return {};
  }
  for (const auto &[id, object] : stored) {
    auto found = live.find(id);
    if (found == live.end()) {
      message = object->name + " is missing from the linked section.";
      return {};
    }
    if (!apply_member(*found->second, *object, message)) return {};
  }
  if (!fit_pair(dest, message)) return {};
  const auto *p = pair.mesh->get<seam::Protection>();
  const auto &fitted = *dest.mesh->mesh_filter()->mesh;
  if (p && !seam::preserves(fitted, p->locks))
    message = "This version replaces locked geometry and restores its saved locks.";
  else if (message.empty() && pair.mesh->mesh_filter()->mesh &&
           blockout_mesh_hash(*pair.mesh->mesh_filter()->mesh) != blockout_mesh_hash(fitted))
    message = "The current mesh edits will be replaced. Review both surfaces.";
  if (message.empty()) message = "Review the restored section against current neighbors.";
  return copy;
}

inline std::unique_ptr<Scene> action(const std::string &root, Scene &scene, GameObject &member,
                                     const std::vector<std::string> &tokens) {
  Pair pair = blockout_pair::resolve(scene, member);
  auto &v = session(root, scene, pair);
  if (v.dir.empty()) {
    Log::warn("Save the scene and select a linked Blockout or mesh first.");
    return {};
  }
  const auto op = tokens.size() > 3 ? tokens[3] : "";
  v.open = true;
  v.message.clear();
  if (op == "restore" && v.preview) {
    auto data = save_scene_text(scene, true);
    if (!data.empty() && v.digest == net::sha256(data)) return std::move(v.preview);
    v.message = "The scene changed. Preview again before restoring.";
  }
  v.preview.reset();
  if (op == "save") {
    auto label = tokens.size() > 4 ? tokens[4] : v.title;
    if (label.empty()) label = "Checkpoint";
    v.message = store(root, scene, pair, false, label) ? "Checkpoint saved." :
                "Checkpoint failed. Check history settings and project write access.";
  } else if (op == "preview") {
    if (v.files.empty()) listing(v);
    if (tokens.size() > 4) {
      const auto &n = tokens[4];
      if (n.empty() || n.size() > 3 || n.find_first_not_of("0123456789") != std::string::npos) return {};
      v.selected = std::atoi(n.c_str()) - 1;
    }
    if (v.selected < 0 || v.selected >= int(v.files.size())) {
      v.selected = 0;
      v.message = "Choose a saved version first.";
      return {};
    }
    auto data = save_scene_text(scene, true);
    if (data.empty()) {
      v.message = "Cannot verify the current scene.";
      return {};
    }
    v.digest = net::sha256(data);
    v.preview = candidate(scene, pair, v.files[v.selected], v.message);
  }
  if (!v.message.empty()) Log::info("%s", v.message.c_str());
  return {};
}

template<class Execute>
void draw(ui::Context &u, ui::Layout &lay, Scene &scene, GameObject &member,
          const std::string &root, Execute execute) {
  auto pair = blockout_pair::resolve(scene, member);
  auto &v = session(root, scene, pair);
  if (!u.foldout(lay.row(), "Geometry history", v.open)) return;
  if (v.dir.empty()) return u.label(lay.row(), "Save the scene to enable history.");
  if (!v.preview && modes(root).history != 1) {
    u.text_field(u.id("checkpoint-name"), lay.row(), v.title, nullptr, "Checkpoint name");
    if (u.button(lay.row(), "Save Checkpoint")) execute("blockout show history save");
  }
  if (!v.preview && v.refresh) listing(v);
  if (!v.preview && !v.files.empty()) {
    std::vector<std::string> labels;
    for (const auto &file : v.files) {
      auto name = fs::stem(file);
      auto label = name.substr(name.find_last_of('-') + 1);
      labels.push_back(label + "  " + name.substr(5,4) + "-" + name.substr(9,2) + "-" + name.substr(11,2) +
                       " " + name.substr(13,2) + ":" + name.substr(15,2) + " UTC");
    }
    std::vector<const char *> choices;
    for (const auto &label : labels) choices.push_back(label.c_str());
    u.combo(u.id("checkpoint-list"), lay.row(), v.selected, choices.data(), int(choices.size()));
    if (u.button(lay.row(), "Preview Restore")) execute("blockout show history preview");
  }
  if (!v.message.empty())
    for (auto span : u.wrap_lines(v.message, std::max(1, lay.area.w - lay.indent)))
      u.label(lay.row(), v.message.substr(span.first, span.second - span.first));
  if (!v.preview) return;
  const auto id = pair.mesh->id;
  u.label(lay.row(), "Current");
  draw_blockout_preview_view(u, lay.row(u.px(110)), scene, {id}, 0);
  u.label(lay.row(), "Proposed");
  draw_blockout_preview_view(u, lay.row(u.px(110)), *v.preview, {id}, id);
  if (u.button(lay.row(), "Restore Both")) execute("blockout show history restore");
  if (u.button(lay.row(), "Cancel Restore")) execute("blockout show history cancel");
}
}  // namespace bl::blockout_history
