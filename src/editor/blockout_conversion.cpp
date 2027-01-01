// SPDX-License-Identifier: GPL-2.0-or-later
#include "editor.h"
#include "blockout_history.h"
#include "../scene/blockout_diagnostics.h"
#include "../core/core.h"
#include "../scene/blockout_pair.h"

namespace bl {

void Editor::blockout_pair_action(GameObject &member, const std::string &action, bool source) {
  if (playing_ || edit_mode_) {
    Log::warn("Switch to Object Mode outside Play before changing a Blockout pair.");
    return;
  }
  if (action == "convert") {
    if (!member.get<Blockout>() || member.blockout_peer) {
      Log::warn("Select an unpaired Blockout to convert.");
      return;
    }
    // Legacy console conversion remains immediate for a simple Blockout. A whole
    // source switch would otherwise hide independent child objects without review.
    std::vector<GameObject *> todo = member.children;
    while (!todo.empty()) {
      auto *child = todo.back();
      todo.pop_back();
      if (child->blockout_peer || (!child->components.empty() && !child->get<BlockoutPiece>() &&
                                    !child->get<BlockoutLeaf>())) {
        open_blockout_review(true);
        return;
      }
      todo.insert(todo.end(), child->children.begin(), child->children.end());
    }
    blockout_jobs_wait(member.id);
    GameObject *mesh = blockout_pair::convert(*scene_, member);
    if (!mesh) {
      Log::warn("Convert needs an active Blockout with a completed, nonempty build.");
      return;
    }
    select(mesh->id);
    mark_changed("Convert Blockout to Editable Mesh");
    return;
  }

  const auto pair = blockout_pair::resolve(*scene_, member);
  if (!pair.source) {
    Log::warn("The selected object has no matching Blockout pair.");
    return;
  }
  if (action == "reapply") {
    if (!pair.source->get<Blockout>()) return;
    auto &review = pair.source->get<Blockout>()->state.reapply;
    if (!source) {
      review.cancel();
      ui_.redraw = true;
      return;
    }
    const auto shown = pair.source->mesh_filter() ? pair.source->mesh_filter()->mesh : MeshPtr{};
    blockout_jobs_wait(pair.source->id);
    if (!shown || review.candidate() != shown.get() || !review.approve(*scene_, member)) {
      Log::warn("Review the latest Blockout conflict before rebuilding.");
      return;
    }
    mark_changed("Rebuild Editable Blockout Mesh");
    return;
  }
  GameObject *target = source ? pair.source : pair.mesh;
  if (action == "show") {
    if (blockout_pair::show(*scene_, member, source))
      mark_changed(source ? "Show Original Blockout" : "Show Editable Mesh");
    else if (!target->active_in_hierarchy()) {
      const auto *p = pair.mesh->get<seam::Protection>();
      if (p && p->review.p && !p->review.p->reason.empty())
        Log::warn("%s Select the linked mesh to review.",p->review.p->reason.c_str());
      else Log::warn("The requested partner is under an inactive object or its own partner.");
      return;
    }
  }
  select(target->id);
}

void Editor::blockout_pair_command(const std::vector<std::string> &t) {
  if (t.size() == 3 && to_lower(t[1]) == "convert" && to_lower(t[2]) == "finished") {
    if (playing_ || edit_mode_ || selection_.empty() || combine_worker_.valid()) return;
    open_blockout_review(true, true);
    apply_blockout_review();
    return;
  }
  GameObject *g = active_object();
  if (g && !g->blockout_peer && (g->get<BlockoutPiece>() || g->get<BlockoutLeaf>())) {
    if (t.size() > 1 && to_lower(t[1]) == "convert") g = blockout_of_piece(*g);
    else while (g && !g->blockout_peer && !g->get<Blockout>()) g = g->parent;
  }
  if (!g) {
    Log::warn("Select a Blockout, one of its pieces or its editable mesh.");
    return;
  }
  const std::string action = t.size() > 1 ? to_lower(t[1]) : "";
  const std::string side = t.size() > 2 ? to_lower(t[2]) : "";
  if (action == "show" && side == "history") {
    if (playing_ || edit_mode_ || collaboration_view_only() || version_control_save_blocked()) return;
    if (!blockout_pair::resolve(*scene_, *g).source) return;
    blockout_jobs_wait();
    commit_undo();
    if (auto result = blockout_history::action(project_root_, *scene_, *g, t)) {
      const auto id = g->id;
      auto_colliders_.cancel();
      scene_ = std::move(result);
      relink_material_assets(*scene_, false);
      finish_object_change("Restore geometry", {id});
      update_blockouts(true);
    }
    return;
  }
  if (action == "show" && t.size() == 4 && (side == "sync" || side == "seam")) {
    if (playing_ || collaboration_view_only() || version_control_save_blocked()) return;
    auto pair = blockout_pair::resolve(*scene_, *g);
    if (!pair.source || pair.source->get<BlockoutPiece>()) return;
    auto *owner = pair.source->get<Blockout>() ? pair.source : blockout_of_piece(*pair.source);
    if (!owner) return;
    auto &peer = *pair.mesh;
    const auto op = to_lower(t[3]);
    auto *policy = peer.get<seam::Protection>();
    if (side == "sync") {
      const int mode = op == "smart" ? seam::Smart : op == "automatic" ? seam::Automatic :
                       op == "manual" ? seam::Manual : -1;
      if (mode < 0 || mode == (policy ? policy->mode : seam::Smart)) return;
      seam::settings(peer).mode = mode;
      mark_changed("Set Blockout mesh sync");
      return;
    }
    if (op == "lock") {
      if (!edit_mode_ || edit_object() != &peer) return Log::warn("Select faces or edges on the linked mesh in Edit Mode.");
      const auto m = peer.mesh_filter()->mesh;
      if (!m || !seam::readable(*m)) return;
      auto keys = seam::decode(policy ? policy->locks : "");
      const auto old = keys.size();
      for (size_t f = 0; f < m->face_count(); ++f) {
        if (elem_ == EditElement::Face && edit_face_selected(f)) keys.insert(seam::face(*m,f));
        if (elem_ == EditElement::Face) continue;
        const size_t start = m->face_offsets[f], end = m->face_offsets[f+1];
        for (size_t i = start; i < end; ++i) {
          size_t j = i+1 == end ? start : i+1;
          auto a = m->corner_verts[i], b = m->corner_verts[j];
          if (elem_ == EditElement::Edge ? edge_sel_.count(Mesh::edge_key(a,b)) != 0 :
              edit_vert_selected(a) && edit_vert_selected(b))
            keys.insert(seam::edge(seam::point(*m,i,true), seam::point(*m,j,true)));
        }
      }
      if (keys.size() == old) return Log::warn("Choose an unlocked face or edge.");
      std::string data;
      for (auto key : keys) data += std::to_string(key) + " ";
      seam::settings(peer).locks = std::move(data);
      mark_changed("Lock selected Blockout seams");
      return;
    }
    if (op == "unlock" && policy && !policy->locks.empty()) {
      policy->locks.clear();
      mark_changed("Clear Blockout seam locks");
      return;
    }
    if (op == "scan") {
      auto report = std::make_shared<std::string>(seam::scan(*owner));
      if (policy) policy->status.p = report;
      Log::info("Blockout seams: %s", report->c_str());
      toast(LogLevel::Info, *report);
      return;
    }
    if (edit_mode_ || owner == pair.source || !policy) return;
    const auto reviewed = policy->review.p;
    blockout_jobs_wait(owner->id);
    if ((op == "apply" || op == "cancel") && reviewed != policy->review.p)
      return Log::warn("The seam changed. Review the new proposal.");
    if (op == "cancel") {
      if (!policy->review.p || !policy->review.p->proposal) return;
      if (peer.active && seam::cancel_partition(*owner)) {
        mark_changed("Cancel shared Blockout changes");
        blockout_jobs_wait(owner->id);
      } else {
        policy->review.p.reset();
        Log::warn("Kept the last approved mesh. Review the changed hierarchy before refreshing.");
      }
      ui_.redraw = true;
      return;
    }
    if (op != "apply" && op != "refresh") return;
    const bool diagnose = blockout_history::diagnostics(project_root_) != 2;
    auto finish = [&](const char *label) {
      if (diagnose) {
        auto report = std::make_shared<std::string>(seam::scan(*owner));
        for (auto *child : owner->children)
          if (auto *target = child->get<seam::Protection>()) target->status.p = report;
        Log::info("Applied Blockout seams: %s", report->c_str());
      }
      mark_changed(label);
    };
    if (op == "apply") {
      if (!policy->review.p || !policy->review.p->proposal) return;
      if (diagnose) Log::info("Before applying Blockout seams: %s", seam::scan(*owner).c_str());
      policy->review.p->approved = true;
    }
    if (!peer.active) {
      if (blockout_pair::show(*scene_, *pair.source, false)) {
        select(peer.id);
        finish("Show Editable Mesh");
      }
      return;
    }
    owner->get<Blockout>()->state.hash_valid = false;
    update_blockouts(true);
    blockout_jobs_wait(owner->id);
    if (owner->get<Blockout>()->state.status.refusal.empty()) finish("Refresh shared Blockout seam");
    return;
  }
  if (action == "show" && t.size() == 4 && side == "rebuild") {
    const auto choice = to_lower(t[3]);
    if (choice == "approve" || choice == "cancel") return blockout_pair_action(*g, "reapply", choice == "approve");
  }
  if (action == "convert" && t.size() == 2) return blockout_pair_action(*g, action, false);
  if ((action == "show" || action == "properties") && t.size() == 3 && (side == "source" || side == "mesh"))
    return blockout_pair_action(*g, action, side == "source");
  Log::warn("blockout convert | blockout show source|mesh | blockout properties source|mesh");
}

void Editor::draw_blockout_pair(GameObject &g, ui::Layout &lay) {
  auto button = [&](const char *label, std::string action, bool source) {
    if (!ui_.button(lay.row(ui_.row_h() + ui_.px(2)), label)) return;
    defer([this, id = g.id, action, source] {
      if (GameObject *member = scene_->find(id)) blockout_pair_action(*member, action, source);
    });
  };
  if (!g.blockout_peer) {
    if (g.get<Blockout>()) {
      button("Convert to Editable Mesh", "convert", false);
      ui_.tooltip("Create an editable mesh and keep the original Blockout hidden and linked for later edits.");
    }
    return;
  }
  const auto pair = blockout_pair::resolve(*scene_, g);
  if (!pair.source) return;
  auto run = [this, id=g.id](const std::string &action) {
    defer([this, id, action] { if (active_object() == scene_->find(id)) command(action); });
  };
  if (!edit_mode_) blockout_history::draw(ui_, lay, *scene_, g, project_root_, run);
  if (!pair.source->get<BlockoutPiece>()) {
    const auto *policy = pair.mesh->get<seam::Protection>();
    const int mode = policy ? policy->mode : seam::Smart;
    ui_.label(lay.row(), "Shared boundary sync");
    const auto cells = ui_.button_cells(lay, {"Smart","Automatic","Manual"}, ui_.row_h()+ui_.px(2));
    const char *names[] = {"Smart","Automatic","Manual"};
    for (int i=0; i<3; ++i)
      if (ui_.button(cells[i], names[i], mode==i)) run(std::string("blockout show sync ")+names[i]);
    auto seam_button = [&](const char *label, const char *op) {
      if (ui_.button(lay.row(), label)) run(std::string("blockout show seam ")+op);
    };
    auto message = [&](const std::string &text) {
      for (auto span : ui_.wrap_lines(text, std::max(1,lay.area.w-lay.indent)))
        ui_.label(lay.row(),text.substr(span.first,span.second-span.first));
    };
    if (edit_mode_ && edit_object() == pair.mesh) seam_button("Lock Selected Faces or Edges","lock");
    if (policy && !policy->locks.empty()) seam_button("Clear Seam Locks","unlock");
    seam_button("Check Seams","scan");
    if (policy && policy->status.p) message(*policy->status.p);
    if (edit_mode_) return;
    if (blockout_partition_group(*pair.source)) {
      const auto *review = policy ? policy->review.p.get() : nullptr;
      if (review && review->proposal) {
        message(review->reason + " Orange shows existing edges. Cyan shows the proposal.");
        seam_button("Apply Proposed Geometry","apply");
        seam_button("Cancel and Keep Edits","cancel");
      }
      else seam_button("Refresh Shared Boundary","refresh");
      const bool source = pair.mesh->active || !pair.source->active;
      button(source ? "Show Original Blockout" : "Show Editable Mesh","show",source);
      return;
    }
  }
  if (auto *piece = pair.source->get<BlockoutPiece>()) {
    const bool show_source = pair.mesh->active || !piece->enabled || !pair.source->active;
    button(show_source ? "Show Original Piece" : "Show Editable Mesh", "show", show_source);
    const bool other_source = &g == pair.mesh;
    button(other_source ? "Original Piece Properties" : "Editable Mesh Properties", "properties", other_source);
    return;
  }
  const auto &review = pair.source->get<Blockout>()->state.reapply;
  if (review.candidate() && pair.mesh->mesh_filter()->mesh && pair.source->mesh_filter()) {
    const std::string message = review.reason() + " Faces: " + std::to_string(pair.mesh->mesh_filter()->mesh->face_count()) +
                                " to " + std::to_string(review.candidate()->face_count()) + ". Show Original to preview.";
    for (const auto &span : ui_.wrap_lines(message, std::max(1, lay.area.w - lay.indent)))
      ui_.label(lay.row(), message.substr(span.first, span.second - span.first));
    const auto shown = pair.source->mesh_filter()->mesh;
    if (ui_.button(lay.row(), "Rebuild and Replace Edits")) defer([this, id = g.id, shown] {
      GameObject *member = scene_->find(id);
      if (!member) return;
      auto live = blockout_pair::resolve(*scene_, *member);
      if (live.source && live.source->get<Blockout>() && live.source->get<Blockout>()->state.reapply.candidate() == shown.get())
        blockout_pair_action(*member, "reapply", true);
    });
    button("Cancel and Keep Edits", "reapply", false);
  }
  const bool show_source = pair.mesh->active || !pair.source->active;
  button(show_source ? "Show Original Blockout" : "Show Editable Mesh", "show", show_source);
  const bool other_source = &g == pair.mesh;
  button(other_source ? "Original Blockout Properties" : "Editable Mesh Properties", "properties", other_source);
}

}  // namespace bl
