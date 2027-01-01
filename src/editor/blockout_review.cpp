// SPDX-License-Identifier: GPL-2.0-or-later
#include "editor.h"
#include "blockout_preview_view.h"
#include "blockout_history.h"
#include "blockout_join_inplace.h"
#include "blockout_join_guard.h"
#include "blockout_repair.h"
#include "blockout_join_offer.h"
#include "../scene/blockout_diagnostics.h"
#include "../core/net.h"
#include "../scene/blockout_selection.h"
#include "../scene/blockout_object.h"
#include "../scene/blockout_sections.h"
#include "../scene/blockout_extract.h"
#include "../scene/blockout_union.h"
#include "../scene/blockout_compound.h"
#include "../scene/blockout_intersections.h"
#include "../scene/reference_apply.h"
#include <algorithm>
#include <chrono>
#include <unordered_set>

namespace bl {
namespace {
using WallChoice = BlockoutJoinChoice;
enum Mode { Compound, Union, Smart, Convert, Editable, CutSections, Repair };
constexpr const char *labels[] = {"Compound", "Boolean Union", "Smart Combine", "Convert to Mesh", "Join Blockouts", "Cut Sections", "Repair Join"};

std::string object_path(const GameObject &g) {
  auto path = g.name + " (#" + std::to_string(g.id) + ")";
  for (auto *p = g.parent; p; p = p->parent) path = p->name + " / " + path;
  return path;
}

bool blockout_tree(GameObject *g) {
  if (!g) return false;
  if (g->get<Blockout>() || g->get<BlockoutPiece>() || g->get<BlockoutLeaf>()) return true;
  return (g->components.empty() || g->get<BlockoutSection>()) && std::any_of(g->children.begin(), g->children.end(), blockout_tree);
}

void collect_targets(GameObject *g, std::vector<GameObject *> &out,
                     std::vector<std::string> *details = nullptr, bool implicit = false) {
  if (!g) return;
  if (g->get<BlockoutLeaf>() && g->parent && g->parent->get<BlockoutPiece>()) g = g->parent;
  if (implicit) {
    auto *piece = g->get<BlockoutPiece>();
    auto *owner = piece ? blockout_of_piece(*g) : g;
    auto *blockout = owner ? owner->get<Blockout>() : nullptr;
    if (!g->active_in_hierarchy() || (piece && !piece->enabled) || (blockout && !blockout->enabled)) {
      if (details) details->push_back("Inactive " + object_path(*g));
      return;
    }
  }
  if ((g->components.empty() || g->get<BlockoutSection>()) && blockout_tree(g)) {
    for (auto *child : g->children) collect_targets(child, out, details, true);
  } else out.push_back(g);
}

bool same_edit(const BlockoutIntersection &a, const BlockoutIntersection &b) {
  return a.first == b.first && a.second == b.second && a.choice == b.choice &&
         a.width == b.width && a.head == b.head && a.offset == b.offset && a.rise == b.rise &&
         a.first_material == b.first_material && a.second_material == b.second_material;
}

void retain_choices(const BlockoutJoinPreview &old, BlockoutJoinPreview &plan) {
  for (auto &w : plan.walls) {
    if (!w.warning.empty()) continue;
    for (const auto &prior : old.walls) {
      if (prior.first != w.first || prior.second != w.second || prior.axis != w.axis || prior.plane != w.plane) continue;
      w.choice = prior.choice;
      w.width = prior.width;
      w.head = prior.head;
      w.offset = prior.offset;
      w.rise = prior.rise;
      w.first_material = prior.first_material;
      w.second_material = prior.second_material;
      break;
    }
  }
}

// Only the affected owners need fresh surfaces. A malformed unrelated building
// elsewhere in the project must not change when these rooms are joined.
bool rebuild(Scene &copy, const std::unordered_set<uint64_t> &affected, std::string &error) {
  for (auto id : affected) {
    auto *g = copy.find(id);
    if (!g || !g->get<Blockout>() || !g->active_in_hierarchy()) continue;
    if (!rebuild_blockout_preview(*g, error)) return false;
  }
  return true;
}

void draw_contact(ui::Context &u, ui::Layout &lay, BlockoutIntersection &w) {
  if (!w.warning.empty()) {
    u.label(lay.row(), "Keep both walls: " + w.warning);
    u.tooltip(w.warning);
    return;
  }
  static const char *choices[] = {"Keep both walls", "Consolidate", "Remove", "Doorway", "Archway"};
  int choice = (int)w.choice;
  if (u.combo(u.id("contact"), lay.row(), choice, choices, 5)) w.choice = (WallChoice)choice;
  if (w.choice == WallChoice::Consolidate) {
    u.label(lay.row(), "First side material");
    u.text_field(u.id("first"), lay.row(), w.first_material);
    u.label(lay.row(), "Second side material");
    u.text_field(u.id("second"), lay.row(), w.second_material);
  }
  if (w.choice != WallChoice::Doorway && w.choice != WallChoice::Arch) return;
  auto field = [&](const char *name, float &v, float low, float high) {
    u.label(lay.row(), name);
    u.float_field(u.id(name), lay.row(), v, 0.01f, low, high);
  };
  field("Width (m)", w.width, 0, w.span);
  field("Height (m)", w.head, 0, w.clearance);
  field("Offset (m)", w.offset, -w.span / 2, w.span / 2);
  if (w.choice == WallChoice::Arch) field("Rise (m)", w.rise, 0, w.head);
}



}  // namespace

uint64_t blockout_repair_offer(Scene &scene, uint64_t revision, uint64_t active) {
  if (auto *g = scene.find(active); g && detached_join(*g)) return active;
  // Only scan when the document changes, even with the Tools panel open.
  struct Offer { uint64_t serial, revision, id; };
  static thread_local Offer cached{};
  if (scene.serial != cached.serial || revision != cached.revision) {
    cached = {scene.serial, revision, 0};
    scene.for_each([&](GameObject &g) {
      if (!cached.id && detached_join(g)) cached.id = g.id;
    });
  }
  return cached.id;
}

struct BlockoutReview {
  Mode mode = Editable;
  std::vector<CutTarget> targets;
  std::string cut_scope;
  bool manual = false;
  uint64_t serial = 0, revision = 0, highlight = 0;
  std::string digest, error, advice;
  std::vector<uint64_t> selected, focus, results, conflicts;
  std::vector<std::string> details, issues;
  std::unique_ptr<Scene> copy;
  BlockoutJoinPreview contacts;
  std::vector<BlockoutIntersection> shown;
  bool whole = false, dependencies = false, finished = false, cutting = true, exclude = false;
  bool mixed = false, cutter = false, pieces = false, stale = false;
  bool volume = false, pivot = false;
  std::string pivot_notice, reason;
  std::vector<uint64_t> destinations;
  int destination = 0;
  bool repair = false;
  int height = 0;
  std::shared_ptr<BlockoutUnion> job;
  std::shared_ptr<BlockoutJoinVolume> volume_job;
  uint64_t volume_root = 0;
  std::future<std::string> pending;

  // The worker owns its input. Reap canceled workers on the UI thread
  // after they finish, without blocking Cancel or Escape.
  ~BlockoutReview() {
    static thread_local std::vector<std::future<std::string>> retired;
    retired.erase(std::remove_if(retired.begin(), retired.end(), [](auto &f) {
      return f.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
    }), retired.end());
    if (pending.valid()) retired.push_back(std::move(pending));
  }
  bool changed() const {
    return mode == Smart && (contacts.walls.size() != shown.size() ||
           !std::equal(contacts.walls.begin(), contacts.walls.end(), shown.begin(), same_edit));
  }
  void result(GameObject *g) {
    if (!g) {
      if (error.empty()) error = "This selection could not be combined.";
      return;
    }
    results = focus = {g->id};
  }
};

bool Editor::has_blockout_selection() const {
  if (!scene_) return false;
  for (auto id : selection_) if (blockout_tree(scene_->find(id))) return true;
  return false;
}

void Editor::open_blockout_review(bool convert) { open_blockout_review(convert, false); }

void Editor::open_blockout_review(bool convert, bool force_finished) {
  if (!scene_ || playing_ || edit_mode_ || selection_.empty() || combine_worker_.valid()) {
    toast(LogLevel::Warning, "Select editable Blockouts in Object Mode after pending work finishes.");
    return;
  }
  blockout_jobs_wait();
  commit_undo();
  combine_preview_.reset();
  blockout_review_ = std::make_shared<BlockoutReview>();
  auto &r = *blockout_review_;
  r.selected = selection_;
  r.serial = scene_->serial;
  r.revision = notice_revision_;
  r.digest = net::sha256(save_scene_text(*scene_, true));
  int rooms = 0;
  std::unordered_set<uint64_t> seen;
  std::vector<GameObject *> targets;
  for (auto id : selection_) collect_targets(scene_->find(id), targets);
  for (auto *g : targets) {
    r.mixed |= !blockout_tree(g);
    r.pieces |= bool(g->get<BlockoutPiece>());
    std::vector<GameObject *> queue{g};
    while (!queue.empty()) {
      auto *p = queue.back();
      queue.pop_back();
      if (!seen.insert(p->id).second) continue;
      if (auto *bp = p->get<BlockoutPiece>()) {
        rooms += bp->is_room();
        r.cutter |= bp->opening || (!bp->is_room() && bp->operation != 0);
      }
      queue.insert(queue.end(), p->children.begin(), p->children.end());
    }
  }
  r.finished = force_finished || (r.pieces && std::any_of(targets.begin(), targets.end(), [](GameObject *g) {
    auto *piece = g->get<BlockoutPiece>();
    return piece && !piece->opening && (piece->is_room() || piece->operation == 0);
  }));
  r.advice = rooms >= 2 ? "Try Smart Combine for rooms with shared walls." :
             r.cutter ? "Try Convert to Mesh to edit a cutter." : "Compound keeps each Blockout editable.";
  r.mode = convert ? Convert : Editable;
  if (!convert && selection_.size() == 1 && targets.size() == 1 && detached_join(*targets.front())) {
    r.repair = true;
    r.mode = Repair;
    r.destinations = repair_targets(*scene_, *targets.front(), r.reason);
    if (!r.reason.empty() && !r.destinations.empty()) r.destination = 1;
  }
  if (targets.size() == 1 && targets.front()->get<BlockoutPiece>()) {
    auto *g = targets.front();
    r.targets = blockout_cut_targets(*g);
    if (!r.targets.empty()) {
      if (!convert) r.mode = CutSections;
      r.cut_scope = g->get<BlockoutPiece>()->cut_sections;
      if (r.cut_scope.empty() && std::none_of(r.targets.begin(), r.targets.end(),
                                              [](const CutTarget &t) { return t.current; }))
        r.cut_scope = "auto";
      r.manual = !r.cut_scope.empty() && r.cut_scope != "auto" && r.cut_scope != "*";
    }
  }
  dialog_ = Dialog::BlockoutReview;
  dialog_shown_ = 0;
  build_blockout_review();
  ui_.redraw = true;
}

void Editor::build_blockout_review() try {
  auto &r = *blockout_review_;
  if (r.pending.valid()) return;
  r.results.clear();
  r.focus = r.selected;
  r.error.clear();
  r.details.clear();
  r.issues.clear();
  r.conflicts.clear();
  r.highlight = 0;
  r.pivot = false;
  r.pivot_notice.clear();
  r.volume_job.reset();
  r.copy.reset();
  if (!scene_ || scene_->serial != r.serial || notice_revision_ != r.revision || selection_ != r.selected) {
    r.stale = true;
    r.error = "The scene or selection changed. Refresh the preview.";
    return;
  }
  std::vector<uint64_t> ids;
  std::unordered_set<uint64_t> affected;
  std::vector<GameObject *> targets;
  for (auto id : r.selected) collect_targets(scene_->find(id), targets, &r.details);
  std::vector<GameObject *> owners;
  for (auto *g : targets) {
    if (!g) { r.error = "A selected object disappeared."; return; }
    const auto id = g->id;
    if (!blockout_tree(g)) {
      if (r.exclude) r.details.push_back("Excluded " + object_path(*g));
      else {
        r.issues.push_back(object_path(*g) + " is not an editable Blockout. Exclude it or convert the Blockout and join meshes.");
        r.conflicts.push_back(id);
      }
      continue;
    }
    if (reference_apply::is_reference(*g)) {
      r.error = object_path(*g) + " is an engine reference. Review it in Live Link.";
      return;
    }
    auto *owner = blockout_of_piece(*g);

    if (r.pieces && r.mode != Convert && r.mode != CutSections) {
      auto *root = g->get<Blockout>() ? g : owner;
      if (!root) { r.error = object_path(*g) + " has no editable Blockout."; return; }
      if (std::find(owners.begin(), owners.end(), root) == owners.end()) owners.push_back(root);
    }
    if (r.whole && owner && g->get<BlockoutPiece>()) g = owner;
    ids.push_back(g->id);
    r.details.push_back("Selected " + object_path(*g));
  }
  if (owners.size() > 1) {
    r.error = "Choose pieces from one Blockout. Nothing has moved.";
    for (auto *root : owners) {
      r.issues.push_back(object_path(*root));
      r.conflicts.push_back(root->id);
    }
  }
  if (!r.issues.empty()) { r.highlight = r.conflicts.front(); return; }
  if (ids.empty()) { r.error = "Select editable Blockouts or pieces."; return; }
  r.copy = scene_->clone();
  Scene &copy = *r.copy;
  if (r.mode == CutSections) {
    auto *g = copy.find(ids.front());
    auto *owner = g ? blockout_of_piece(*g) : nullptr;
    if (!owner || !g->get<BlockoutPiece>() || (r.manual && r.cut_scope.empty())) {
      r.error = "Select a section to cut.";
      return;
    }
    g->get<BlockoutPiece>()->cut_sections = r.cut_scope;
    if (!rebuild_blockout_preview(*owner, r.error)) return;
    r.focus = {owner->id};
    r.results = {g->id};
    return;
  }
  if (r.mode == Convert) {
    auto *result = extract_blockout_pieces(copy, ids, r.finished, r.cutting, r.details, r.error);
    if (!result) {
      for (auto id : ids)
        if (r.error.find("(#" + std::to_string(id) + ")") != std::string::npos) {
          r.highlight = id;
          break;
        }
      if (!r.highlight) r.highlight = ids.front();
      return;
    }
    copy.for_each([&](GameObject &g) {
      if (g.blockout_peer && !scene_->find(g.id) && g.active_in_hierarchy() && g.mesh_filter())
        r.results.push_back(g.id);
    });
    if (r.results.empty()) r.results.push_back(result->id);
    if (r.finished && blockout_history::diagnostics(project_root_) != 2) {
      std::unordered_set<uint64_t> scanned;
      for (auto id : r.results) {
        auto *mesh = copy.find(id);
        auto *owner = mesh ? blockout_of_piece(*mesh) : nullptr;
        if (owner && scanned.insert(owner->id).second)
          r.details.push_back(owner->name + " - " + seam::scan(*owner));
      }
    }
    r.focus = r.results;
    return;
  }
  if (r.mode == Repair) {
    if (r.destination <= 0 || size_t(r.destination) > r.destinations.size()) {
      r.error = "Choose the original Blockout to preview the repair.";
      return;
    }
    auto *source = copy.find(ids.front());
    auto *target = copy.find(r.destinations[r.destination - 1]);
    if (!source || !target || !detached_join(*source)) {
      r.error = "The join changed. Refresh the preview.";
      return;
    }
    r.details.push_back("Proposed parent: " + object_path(*target));
    r.result(repair_join(copy, *source, *target, r.details, r.error));
    r.focus = {target->id};
    return;
  }
  // A piece selection must never fall back to extracting separate Blockout owners.
  if (r.mode == Editable && r.pieces) {
    if (r.whole || owners.size() != 1 || ids.size() < 2) {
      r.error = "Choose two or more pieces inside the same Blockout.";
      return;
    }
    auto *owner = copy.find(owners.front()->id);
    if (!owner || !owner->get<Blockout>() || !owner->get<Blockout>()->enabled ||
        owner->blockout_peer || owner->get<BlockoutBaked>() || !owner->active_in_hierarchy()) {
      r.error = "Use an enabled, editable and unlinked Blockout.";
      return;
    }
    const bool rooms = std::all_of(ids.begin(), ids.end(), [&](uint64_t id) {
      auto *piece = copy.find(id)->get<BlockoutPiece>();
      return piece && piece->is_room();
    });
    if (!blockout_repair::rebuild_original(*owner, r.error)) return;
    r.pivot = true;
    auto name = unique_object_name(rooms ? "Joined Rooms" : "Joined Pieces");
    auto *group = join_pieces_inplace(copy, *owner, ids, name, r.volume, r.details, r.error);
    if (!group || !rebuild_blockout_preview(*owner, r.error)) return;
    if (!guard_joined_pieces(*owners.front(), *owner, r.details, r.conflicts, r.error)) {
      for (auto id : r.conflicts)
        if (auto *g = scene_->find(id)) r.issues.push_back(object_path(*g));
      if (!r.conflicts.empty()) r.highlight = r.conflicts.front();
      return;
    }
    r.result(group);
    r.focus = {owner->id};
    r.details.push_back("After: " + object_path(*group));
    return;
  }
  auto scope = prepare_blockout_selection(copy, ids, r.whole, r.dependencies, r.mode == Union, r.mode == Editable);
  r.details.insert(r.details.end(), scope.details.begin(), scope.details.end());
  r.issues = std::move(scope.conflicts);
  r.conflicts = std::move(scope.conflict_ids);
  if (!r.conflicts.empty()) r.highlight = r.conflicts.front();
  if (!r.issues.empty()) return;
  if (scope.owners.size() < 2) {
    r.error = "Select at least two independent pieces or Blockouts. For a single piece, choose Convert to Mesh.";
    return;
  }
  affected.insert(scope.remaining.begin(), scope.remaining.end());
  if (r.mode == Editable) {
    if (!rebuild(copy, affected, r.error)) return;
    auto *joined = join_editable_sections(copy, scope.owners, unique_object_name("Joined Blockout"), r.error);
    if (!joined || !rebuild_blockout_preview(*joined, r.error)) return;
    r.pivot = true;
    auto job = std::make_shared<BlockoutJoinVolume>();
    if (!center_blockout_join(*joined, r.volume, r.pivot_notice, r.error, job.get())) return;
    if (job->inputs.empty()) return r.result(joined);
    r.volume_root = joined->id;
    r.volume_job = job;
    r.pending = std::async(std::launch::async, [job] {
      return job->build() ? std::string() : std::string("Cannot resolve overlapping solids. Using Bounding Box Center.");
    });
    return;
  }
  affected.insert(scope.owners.begin(), scope.owners.end());
  if (!rebuild(copy, affected, r.error)) return;
  r.focus = scope.owners;
  if (r.mode == Compound) {
    r.result(blockout_compound(copy, scope.owners, unique_object_name("Compound"), r.error));
    return;
  }
  if (r.mode == Union) {
    r.job = blockout_union_prepare(copy, scope.owners, r.error);
    if (!r.job) return;
    r.pending = std::async(std::launch::async, [job = r.job] {
      std::string failure;
      if (!blockout_union_build(*job, failure) && failure.empty()) failure = "No valid solid produced.";
      return failure;
    });
    return;
  }
  BlockoutJoinPreview plan;
  if (!blockout_preview_intersections(copy, scope.owners, plan, r.error)) {
    r.contacts = {};
    r.shown.clear();
    return;
  }
  retain_choices(r.contacts, plan);
  r.contacts = std::move(plan);
  r.shown = r.contacts.walls;
  auto *group = blockout_smart_combine(copy, r.contacts, r.error);
  if (group) for (auto *child : group->children)
    if (child->get<Blockout>()) affected.insert(child->id);
  if (group && rebuild(copy, affected, r.error)) r.result(group);
} catch (const std::exception &e) {
  blockout_review_->error = e.what();
  blockout_review_->results.clear();
}

void Editor::apply_blockout_review() {
  if (!blockout_review_ || dialog_ != Dialog::BlockoutReview) return;
  auto &r = *blockout_review_;
  if (!r.copy || r.pending.valid() || r.results.empty() || r.changed() || !r.error.empty()) return;
  if (playing_ || edit_mode_ || collaboration_view_only() || version_control_save_blocked()) {
    r.error = "Use Object Mode in an editable project.";
    return;
  }
  blockout_jobs_wait();
  if (!scene_ || scene_->serial != r.serial || notice_revision_ != r.revision || selection_ != r.selected ||
      net::sha256(save_scene_text(*scene_, true)) != r.digest) {
    r.stale = true;
    r.error = "The scene or selection changed. Refresh the preview.";
    r.results.clear();
    return;
  }
  commit_undo();
  auto_colliders_.cancel();
  // As with undo, retire the previous scene only between frames. All preceding
  // operations (including mesh builds) have run on a private scene.
  scene_ = std::move(r.copy);
  relink_material_assets(*scene_, false);
  finish_object_change(labels[r.mode], r.results);
  if (r.mode == Editable || r.mode == Repair) for (auto id : r.results) expanded_.erase(id);
  update_blockouts(true);
  blockout_review_.reset();
  ui_.close_popups();
  dialog_shown_ = 0;
  dialog_ = Dialog::None;
  ui_.redraw = true;
}

void Editor::draw_blockout_review() {
  if (!blockout_review_) { dialog_ = Dialog::None; return; }
  auto &r = *blockout_review_;
  auto &u = ui_;
  if (r.pending.valid()) {
    if (r.pending.wait_for(std::chrono::seconds(0)) != std::future_status::ready) u.redraw = true;
    else {
      try {
        r.error = r.pending.get();
        if (r.volume_job) {
          auto *root = r.copy->find(r.volume_root);
          const Vec3 *center = r.error.empty() ? &r.volume_job->center : nullptr;
          r.pivot_notice = std::move(r.error);
          r.error.clear();
          if (root && center_blockout_join(*root, false, r.pivot_notice, r.error, nullptr, center)) r.result(root);
        } else if (r.error.empty())
          r.result(blockout_union_apply(*r.copy, *r.job, unique_object_name("Boolean Union"), r.error));
      } catch (const std::exception &e) { r.error = e.what(); }
      r.job.reset();
      r.volume_job.reset();
    }
  }
  const bool busy = r.pending.valid();
  const int gap = u.px(6);
  const int h = std::max(u.row_h() * 3, std::min(u.px(595), fb_.height - 4 * u.row_h() - gap * 6));
  const Recti area = u.popup_row(h);
  const int scroll = u.begin_scroll(u.id("blockout_review_scroll"), area, r.height);
  ui::Layout lay{{area.x + gap, area.y, area.w - gap * 4, area.h}, area.y - scroll + gap};
  lay.row_h = u.row_h() + u.px(2);
  auto text = [&](const std::string &s, uint32_t color) {
    for (const auto &line : u.wrap_lines(s, std::max(1, lay.area.w - gap)))
      u.label(lay.row(), s.substr(line.first, line.second - line.first), color);
  };
  bool refresh = false;
  const Mode primary = r.repair ? Repair : r.targets.empty() ? Editable : CutSections;
  if (u.button_enabled(lay.row(), labels[primary], !busy, "Building preview", r.mode == primary)) {
    r.mode = primary;
    r.whole = false;
    refresh = true;
  }
  const auto modes = u.button_cells(lay, {labels[0], labels[1], labels[2], labels[3]}, lay.row_h);
  for (int i = 0; i < 4; ++i) {
    const bool available = i != Union || meshops::boolean_available();
    if (u.button_enabled(modes[i], labels[i], available && !busy, available ? "Building preview" :
                         "Boolean Union requires Blendity Full.", i == r.mode)) {
      r.mode = Mode(i);
      refresh = true;
    }
  }
  if (r.mode == Repair) {
    text(r.reason.empty() ? "Original parent unknown. Choose a destination." : r.reason, u.theme.text_dim);
    std::vector<std::string> paths{"Choose destination..."};
    for (auto id : r.destinations) {
      auto *g = scene_->find(id);
      paths.push_back(g ? object_path(*g) : "Missing Blockout");
    }
    std::vector<const char *> options;
    for (const auto &path : paths) options.push_back(path.c_str());
    if (u.combo(u.id("repair_parent"), lay.row(), r.destination, options.data(), int(options.size()))) refresh = true;
    if (r.destination < 0 || size_t(r.destination) >= paths.size()) r.destination = 0;
    text(paths[r.destination], u.theme.text);
  }
  else if (r.mode == Editable) text(r.pieces ? "Group inside the original Blockout. Keep cuts and handles." :
                                  "One editable Blockout. Keep visible surfaces, UVs, materials and handles.", u.theme.text_dim);
  else if (r.mode == CutSections) text("Preview which sections this cut can change.", u.theme.text_dim);
  else text(r.advice, u.theme.text_dim);
  if (!meshops::boolean_available()) text("Boolean Union requires Blendity Full.", u.theme.text_dim);
  if (r.mode == Editable && r.pivot && !busy) {
    const auto centers = u.button_cells(lay, {"Bounding Box Center", "Volume Center"}, lay.row_h);
    if (u.button(centers[0], "Bounding Box Center", !r.volume) && r.volume)
      r.volume = false, refresh = true;
    if (u.button(centers[1], "Volume Center", r.volume) && !r.volume)
      r.volume = true, refresh = true;
  }
  auto toggle = [&](const char *name, bool &value) {
    if (u.button_enabled(lay.row(), name, !busy, "Building preview", value)) {
      value = !value;
      refresh = true;
    }
  };
  if (r.mixed) toggle("Exclude non-Blockout objects", r.exclude);
  if (r.mode == CutSections) {
    const auto controls = u.button_cells(lay, {"Automatic", "Current", "Selected", "Entire Blockout"}, lay.row_h);
    if (u.button(controls[0], "Automatic", r.cut_scope == "auto"))
      r.manual = false, r.cut_scope = "auto", refresh = true;
    auto current = std::find_if(r.targets.begin(), r.targets.end(), [](const CutTarget &t) { return t.current; });
    if (current != r.targets.end() && u.button(lay.row(), "Continue Through Shared Walls", !r.manual && r.cut_scope.empty()))
      r.manual = false, r.cut_scope.clear(), refresh = true;
    if (u.button_enabled(controls[1], "Current", current != r.targets.end(), "This cut is outside a section.",
                         current != r.targets.end() && r.cut_scope == current->key))
      r.manual = true, r.cut_scope = current->key, refresh = true;
    if (u.button(controls[2], "Selected", r.manual)) {
      if (!r.manual) r.cut_scope.clear();
      r.manual = true;
      refresh = true;
    }
    if (u.button(controls[3], "Entire Blockout", r.cut_scope == "*"))
      r.manual = false, r.cut_scope = "*", refresh = true;
    auto included = [&](const CutTarget &t) {
      if (r.cut_scope.empty() && !r.manual) return t.current;
      return r.cut_scope == "auto" ? t.touching : blockout_scope_contains(r.cut_scope, t.key);
    };
    for (const auto &t : r.targets) {
      const auto name = t.name + " (#" + t.key + ")";
      const bool selected = included(t);
      if (u.button(lay.row(), name, selected)) {
        std::string next;
        for (const auto &other : r.targets) {
          bool enabled = included(other);
          if (t.key == other.key) enabled = !enabled;
          if (enabled) next += (next.empty() ? "" : ",") + other.key;
        }
        r.cut_scope = next;
        r.manual = true;
        refresh = true;
      }
    }
  } else if (r.pieces) {
    const auto scope = u.button_cells(lay, {"Selected pieces", "Whole Blockouts"}, lay.row_h);
    for (int i = 0; i < 2; ++i) {
      if (u.button_enabled(scope[i], i ? "Whole Blockouts" : "Selected pieces", !busy, "Building preview", r.whole == bool(i))) {
        r.whole = i != 0;
        refresh = true;
      }
    }
  }
  if (r.mode == Convert && r.pieces && !r.whole) {
    auto pair = [&](const char *first, const char *second, bool &value) {
      const auto cells = u.button_cells(lay, {first, second}, lay.row_h);
      if (u.button(cells[0], first, !value)) value = false, refresh = true;
      if (u.button(cells[1], second, value)) value = true, refresh = true;
    };
    pair("Individual Shape", "Finished Geometry", r.finished);
    if (!r.finished && r.cutter) pair("Independent solid", "Keep cutting", r.cutting);
    if (r.finished) text("Uses the finished surface, including cuts.", u.theme.text_dim);
    else text("Individual shapes can close shared openings.", u.theme.text_dim);
  } else if (r.mode != Editable && r.mode != CutSections && r.mode != Convert && !r.whole && r.pieces) {
    toggle("Include dependencies", r.dependencies);
  }
  if (refresh) {
    r.contacts = {};
    r.shown.clear();
    build_blockout_review();
  }
  if (r.pending.valid()) text(r.volume_job ? "Measuring occupied volume..." : "Building Boolean Union...", u.theme.accent);
  if (!r.pivot_notice.empty()) text(r.pivot_notice, u.theme.accent);
  if (!r.error.empty()) text(r.error, u.theme.accent);
  for (size_t i = 0; i < r.issues.size(); ++i) {
    const uint64_t id = i < r.conflicts.size() ? r.conflicts[i] : 0;
    u.push_id(int(i));
    text(r.issues[i], u.theme.accent);
    if (id && u.button(lay.row(), "Highlight Conflict", id == r.highlight)) r.highlight = id;
    u.pop_id();
  }
  const bool dirty = r.changed();
  const bool result = !dirty && !r.results.empty() && r.error.empty();
  if (!result) text(dirty ? "Update Preview to see the edited walls." : "Current selection", u.theme.text_dim);
  if (result && r.mode == Repair) {
    text("Current", u.theme.text_dim);
    draw_blockout_preview_view(u, lay.row(u.px(118)), *scene_, {r.selected.front(), r.focus.front()}, 0);
    text("After repair", u.theme.text_dim);
  }
  if (scene_) draw_blockout_preview_view(u, lay.row(std::max(u.px(120), h / 3)),
                                          result ? *r.copy : *scene_, result ? r.focus : r.selected, r.highlight, result && (r.pivot || r.mode == Repair) ? r.results.front() : 0);
  if (r.mode == Smart && r.copy) {
    for (size_t i = 0; i < r.contacts.walls.size(); ++i) {
      auto &w = r.contacts.walls[i];
      auto *a = r.copy->find(w.first), *b = r.copy->find(w.second);
      if (!a || !b) continue;
      u.push_id(int(i));
      text(object_path(*a) + " + " + object_path(*b), u.theme.text_bright);
      draw_contact(u, lay, w);
      u.pop_id();
    }
  }
  for (const auto &line : r.details) text(line, u.theme.text);
  if (result && (r.mode != Compound || r.pieces))
    text("Check collision shapes and rebake lighting if the surface changes.", u.theme.text_dim);
  r.height = lay.y - area.y + scroll + gap;
  u.end_scroll();
  const Recti footer = u.popup_row(lay.row_h + 2 * gap);
  const Recti cancel{footer.x + gap, footer.y + gap, footer.w / 3 - gap, lay.row_h};
  const Recti apply{cancel.right() + gap, cancel.y, footer.right() - cancel.right() - 2 * gap, lay.row_h};
  if (u.button(cancel, "Cancel")) {
    u.close_popups();
    dialog_shown_ = 0;
    dialog_ = Dialog::None;
    blockout_review_.reset();
    return;
  }
  if (r.stale) {
    if (u.button(apply, "Refresh Preview")) defer([this, convert = r.mode == Convert] { open_blockout_review(convert); });
  } else if (r.changed()) {
    if (u.button(apply, "Update Preview")) build_blockout_review();
  } else if (u.button_enabled(apply, std::string("Apply ") + labels[r.mode], result && !r.stale,
                              "Resolve conflicts and review the preview first.")) {
    defer([this] { apply_blockout_review(); });
  }
}
}  // namespace bl
