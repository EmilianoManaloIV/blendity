// SPDX-License-Identifier: GPL-2.0-or-later
#include "editor.h"
#include "editor_collaboration.h"
#include "../core/edit_epoch.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace bl {
namespace {

std::string abbreviated(const std::string &value, size_t limit = 72) {
  if (value.size() <= limit) return value;
  return value.substr(0, limit) + "...";
}

std::string command_text(const std::string &line, size_t words) {
  size_t at = 0;
  for (size_t i = 0; i < words; ++i) {
    at = line.find_first_not_of(" \t", at);
    if (at == std::string::npos) return {};
    at = line.find_first_of(" \t", at);
    if (at == std::string::npos) return {};
  }
  at = line.find_first_not_of(" \t", at);
  return at == std::string::npos ? std::string() : line.substr(at);
}

std::string key_for_object(const collab::EditorView &view, uint64_t id) {
  for (const auto &entry : view.object_ids)
    if (entry.second == id) return entry.first;
  return {};
}

}  // namespace

void Editor::collaboration_tick() {
  const bool changed = collaboration_->acknowledge();
  if (!collab_follow_) return;
  if (collab_bound_scene_ && collab_bound_scene_ != scene_.get()) {
    collab_follow_ = false;
    collab_dirty_ = false;
    collab_capture_failed_ = false;
    collab_capture_serial_ = 0;
    collab_base_.reset();
    collaboration_annotations_.clear();
    return;
  }
  if (changed) {
    const auto view = collaboration_->view();
    if (collab_capture_serial_ && view.capture_serial == collab_capture_serial_) {
      collab_capture_failed_ = !view.capture_ok;
      if (view.capture_ok && view.capture_base) collab_base_ = view.capture_base;
      if (view.capture_ok && collab_capture_serial_ == collab_edit_serial_) {
        collab_dirty_ = false;
        scene_dirty_ = false;
      }
      collab_capture_serial_ = 0;
    }
    collaboration_annotations_.clear();
    for (const auto &label : view.labels) {
      const auto it = view.object_ids.find(label.first);
      if (it != view.object_ids.end())
        collaboration_annotations_.push_back({it->second, {}, abbreviated(label.second, 48)});
    }
    for (const auto &pin : view.pins) {
      const auto end = pin.second.find('\n');
      if (end == std::string::npos) continue;
      const std::string target = pin.second.substr(0, end);
      const auto it = view.object_ids.find(target);
      const std::string text = abbreviated(pin.second.substr(end + 1), 48);
      if (it != view.object_ids.end()) {
        collaboration_annotations_.push_back({it->second, {}, text});
        continue;
      }
      Vec3 point;
      if (std::sscanf(target.c_str(), "@%f,%f,%f", &point.x, &point.y, &point.z) == 3 &&
          std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.z))
        collaboration_annotations_.push_back({0, point, text});
    }
  }
  if (interacting() || playing_ || pending_change_ || file_jobs_running() || render_job_) return;
  if (collab_dirty_ && scene_ && collab_base_) {
    if (collab_capture_serial_ || collab_capture_failed_) return;
    const auto view = collaboration_->view();
    if (view.busy) return;
    if (collaboration_->enqueue({collab::Action::Capture, {collab_base_->scene}, scene_->clone(),
                                 collab_base_, collab_edit_serial_}))
      collab_capture_serial_ = collab_edit_serial_;
    return;
  }
  if (!collab_base_ && scene_dirty_ &&
      (!collab_initial_publication_ || collab_initial_serial_ != collab_edit_serial_)) return;
  auto next = collaboration_->take_scene();
  if (next.scene) {
    const auto selected = selection_;
    const uint64_t active = active_;
    const bool restore_edit_mode = edit_mode_ && collab_base_ && next.base &&
                                   collab_base_->scene == next.base->scene;
    open_scene_landed({}, std::move(next.scene), true);
    collab_bound_scene_ = scene_.get();
    collab_base_ = std::move(next.base);
    collab_initial_publication_ = false;
    // A remote scene update keeps the local selection if its objects still exist.
    selection_ = selected;
    active_ = active;
    prune_selection();
    if (restore_edit_mode && active_) enter_edit_mode();
    edit_epoch::bump();
    ui_.redraw = true;
  }
}

void Editor::draw_collaboration_annotations(const Recti &view) {
  if (collab_bound_scene_ != scene_.get()) return;
  for (const auto &annotation : collaboration_annotations_) {
    Vec3 point = annotation.point;
    if (annotation.object) {
      const GameObject *object = scene_->find(annotation.object);
      if (!object || !object->active_in_hierarchy()) continue;
      point = object->world_position();
    }
    Vec2 projected;
    float depth = 0;
    if (!scene_r3d_.project(point, projected, depth) || !std::isfinite(projected.x) || !std::isfinite(projected.y) ||
        projected.x < 0 || projected.y < 0 || projected.x >= view.w || projected.y >= view.h) continue;
    const int x = view.x + static_cast<int>(projected.x);
    const int y = view.y + static_cast<int>(projected.y);
    if (!view.contains(x, y)) continue;
    auto &u = ui_;
    const int padding = u.px(4);
    Recti background{x + padding, y - u.row_h(), u.font.text_width(annotation.text) + 2 * padding, u.row_h()};
    u.canvas.fill_rect(background.intersect(view), Color::hex(0x163141, 230));
    u.canvas.text(u.font, background.x + padding, background.y + padding, annotation.text, Color::hex(0xFFFFFF));
  }
}

bool Editor::collaboration_undo() {
  if (!collaboration_ || !collab_follow_ || collab_bound_scene_ != scene_.get() || interacting()) return false;
  if (collab_dirty_ || collab_capture_serial_) {
    Log::warn("Finish the local shared edit before undoing a published change");
    return true;
  }
  if (!collaboration_->enqueue({collab::Action::Undo, {}, {}})) Log::warn("Collaboration is still processing an edit");
  return true;
}

bool Editor::collaboration_command(const std::vector<std::string> &args, const std::string &line) {
  using collab::Action;
  const auto arg = [&](size_t i) -> std::string { return i < args.size() ? args[i] : std::string{}; };
  const std::string operation = arg(1);
  if (operation.empty() || operation == "panel") {
    dialog_ = Dialog::Collaboration;
    return true;
  }
  if (!collaboration_)
    collaboration_ = std::make_unique<collab::EditorCollaboration>(
        std::filesystem::u8path(fs::join(project_root_, ".blendity-collaboration")));
  const auto send = [&](Action action, std::vector<std::string> values = {}, std::unique_ptr<Scene> snapshot = {}) {
    const bool queued = collaboration_->enqueue({action, std::move(values), std::move(snapshot)});
    if (!queued)
      Log::warn("Collaboration is still processing your changes");
    ui_.redraw = true;
    return queued;
  };
  if (operation == "create" || operation == "addscene") {
    if (!scene_ || playing_ || interacting() || pending_change_ || collab_dirty_ || collab_capture_serial_) return true;
    auto snapshot = scene_->clone();
    const std::string name = command_text(line, 2);
    if (send(operation == "create" ? Action::Create : Action::AddScene, {name}, std::move(snapshot))) {
      collab_follow_ = true;
      collab_initial_publication_ = !collab_base_;
      collab_initial_serial_ = collab_edit_serial_;
    }
  }
  else if (operation == "open" || operation == "scene" || operation == "join" || operation == "join-session") {
    if (pending_change_ || (!collab_base_ && scene_dirty_) || collab_dirty_ || collab_capture_serial_) {
      Log::warn("Save the current scene before switching to a shared copy");
      return true;
    }
    const bool queued = operation == "open" ? send(Action::Open) : operation == "scene" ?
        send(Action::ChooseScene, {arg(2)}) :
        send(operation == "join" ? Action::Join : Action::JoinHosted, {arg(2), arg(3), arg(4)});
    if (queued) {
      collab_follow_ = true;
      collab_initial_publication_ = false;
    }
  }
  else if (operation == "host-session") send(Action::StartHosting, {arg(2), "", arg(3)});
  else if (operation == "offer") send(Action::Offer, {arg(2)});
  else if (operation == "approve") send(Action::Approve, {arg(2), arg(3)});
  else if (operation == "offline") send(Action::Offline);
  else if (operation == "note") {
    const auto view = collaboration_->view();
    send(Action::Note, {arg(2) == "project" ? "" : view.scene, command_text(line, 3), view.head});
  }
  else if (operation == "label") send(Action::Label, {key_for_object(collaboration_->view(), active_), command_text(line, 2)});
  else if (operation == "pin") {
    std::string target = key_for_object(collaboration_->view(), active_);
    if (target.empty()) target = strprintf("@%.9g,%.9g,%.9g", cam_.pivot.x, cam_.pivot.y, cam_.pivot.z);
    send(Action::Pin, {std::move(target), command_text(line, 2)});
  }
  else if (operation == "sharefile") send(Action::Attachment, {command_text(line, 2)});
  else if (operation == "savefile") send(Action::SaveAttachment, {arg(2), command_text(line, 3)});
  else if (operation == "shareasset") send(Action::ShareAsset, {command_text(line, 2)});
  else if (operation == "installassets") send(Action::InstallAssets);
  else if (operation == "listen") send(Action::LanListen);
  else if (operation == "discover") send(Action::LanFind, {arg(2)});
  else if (operation == "resolve") send(Action::Resolve, {arg(2), arg(3), command_text(line, 4)});
  else if (operation == "undo") send(Action::Undo);
  else if (operation == "status") {
    const auto view = collaboration_->view();
    Log::info("Collaboration: %s, %s, %zu peers, scene %s", view.role.c_str(), view.status.c_str(),
              view.peers, view.scene.c_str());
    for (const auto &entry : view.scenes) Log::info("Shared scene %s: %s", entry.first.c_str(), entry.second.c_str());
    for (const auto &entry : view.conflicts) Log::warn("Unresolved record: %s", entry.first.c_str());
  }
  else Log::info("collaboration [panel|create|open|addscene|scene|offer|join|approve|offline|listen|discover|note|label|pin|sharefile|savefile|resolve|undo|status]");
  return true;
}

void Editor::collaboration_panel() {
  auto &u = ui_;
  const auto label = [&](const std::string &text, bool quiet = false) {
    Recti row = u.popup_row();
    row.x += u.px(10);
    row.w -= u.px(20);
    u.label(row, text, quiet ? u.theme.text_dim : u.theme.text_bright);
  };
  const auto field = [&](const char *id, const char *placeholder, std::string &value) {
    Recti row = u.popup_row(u.row_h() + u.px(6));
    u.text_field(u.id(id), {row.x + u.px(10), row.y + u.px(3), row.w - u.px(20), row.h - u.px(6)},
                 value, nullptr, placeholder);
  };
  const auto action = [&](const char *text, const std::vector<std::string> &args, const std::string &line = "") {
    if (u.menu_item(text)) collaboration_command(args, line);
  };
  label("Shared Project");
  const auto join_section = [&] {
    field("collab_session_link", "Private session link", collab_session_link_);
    field("collab_lan_address", "Host IPv4 address (optional)", collab_lan_address_);
    action("Join Session", {"collaboration", "join-session", collab_session_link_, collab_lan_address_, collab_ice_});
  };
  if (!collaboration_) {
    label("Open a project copy or create one from this scene.", true);
    field("collab_name", "Shared project name", collab_project_name_);
    action("Create Shared Project", {"collaboration", "create"}, "collaboration create " + collab_project_name_);
    action("Open Local Shared Copy", {"collaboration", "open"});
    join_section();
    field("collab_offer", "Host offer", collab_invite_);
    field("collab_digest", "Confirmed sender digest", collab_digest_);
    field("collab_ice", "Optional STUN or TURN address", collab_ice_);
    field("collab_legacy_lan_address", "Local host IPv4 address, or leave blank", collab_lan_address_);
    action("Find Local Host", {"collaboration", "discover", collab_lan_address_});
    action("Join Shared Project", {"collaboration", "join", collab_invite_, collab_digest_, collab_ice_});
    return;
  }
  using collab::Action;
  const auto view = collaboration_->view();
  const auto send = [&](Action how, std::vector<std::string> args = {}) {
    if (!collaboration_->enqueue({how, std::move(args), {}})) Log::warn("Collaboration queue is full");
  };
  label((view.project.empty() ? "Local copy" : view.project) + "  ·  " + view.role + "  ·  " +
        std::to_string(view.peers) + (view.peers == 1 ? " peer" : " peers"));
  if (!view.status.empty()) label(abbreviated(view.status), true);
  if (collab_capture_failed_) {
    label("Local edit is still open. Save As keeps a separate copy.", true);
    if (u.menu_item("Retry Publishing Local Edit")) collab_capture_failed_ = false;
  }
  if (view.project.empty()) {
    field("collab_name", "Shared project name", collab_project_name_);
    action("Create Shared Project", {"collaboration", "create"}, "collaboration create " + collab_project_name_);
  }
  if (view.hosting) {
    label(std::to_string(view.peers + 1) + " of " + std::to_string(view.seats) + " seats used");
    if (view.pending_joins) label(std::to_string(view.pending_joins) + " pending joins", true);
    field("collab_seats", "Participant limit (2–8)", collab_seat_limit_);
    if (u.menu_item("Apply Participant Limit")) send(Action::SessionLimit, {collab_seat_limit_});
    if (u.menu_item("Create Private Join Link")) send(Action::IssueSessionInvite);
    if (!view.session_link.empty() && u.menu_item("Copy Private Join Link") && window_)
      set_clipboard(window_, view.session_link);
    if (u.menu_item("Revoke Pending Invitations")) send(Action::RevokeSessionInvites);
  }
  else if (view.role == "Offline") {
    if (!view.project.empty()) {
      field("collab_seats", "Participant limit (2–8)", collab_seat_limit_);
      action("Host Session", {"collaboration", "host-session", collab_seat_limit_, collab_ice_});
    }
    join_section();
  }
  if (!view.hosting) {
  field("collab_ice", "Optional STUN or TURN address", collab_ice_);
  action("Create Peer Invite", {"collaboration", "offer", collab_ice_});
  u.submenu("Local Network", u.px(480), [&] {
    action("Advertise on LAN", {"collaboration", "listen"});
    field("collab_lan_address", "Local host IPv4 address, or leave blank", collab_lan_address_);
    action("Find Local Host", {"collaboration", "discover", collab_lan_address_});
    if (!view.lan_invite.empty() && u.menu_item("Use Received LAN Invite")) collab_invite_ = view.lan_invite;
  });
  field("collab_offer", "Remote offer or answer", collab_invite_);
  field("collab_digest", "Confirmed sender digest", collab_digest_);
  action("Join Shared Project", {"collaboration", "join", collab_invite_, collab_digest_, collab_ice_});
  action("Approve Peer Answer", {"collaboration", "approve", collab_invite_, collab_digest_});
  if (!view.invite.empty()) {
    if (u.menu_item("Copy Offer or Answer") && window_) set_clipboard(window_, view.invite);
    if (u.menu_item("Copy Invite Digest") && window_) set_clipboard(window_, view.digest);
  }
  }
  action("Work Offline", {"collaboration", "offline"});
  if (view.project.empty()) return;

  u.submenu("Shared Scenes", u.px(360), [&] {
    action("Publish Current Scene as New", {"collaboration", "addscene"});
    for (const auto &entry : view.scenes) {
      u.push_id(entry.first.c_str());
      if (u.menu_item(entry.second, nullptr, entry.first == view.scene))
        collaboration_command({"collaboration", "scene", entry.first}, {});
      u.pop_id();
    }
  });

  u.submenu("Shared Notes and Labels", u.px(480), [&] {
    const std::string object = key_for_object(view, active_);
    const auto current = view.labels.find(object);
    if (current != view.labels.end()) label(abbreviated(current->second));
    field("collab_note", "Note, label or pinned comment", collab_note_);
    if (u.menu_item("Load Project Note")) {
      collab_note_ = view.project_note;
      collab_note_scene_.clear();
      collab_note_revision_ = view.head;
    }
    if (u.menu_item("Save Project Note"))
      send(Action::Note, {"", collab_note_, collab_note_scene_.empty() && !collab_note_revision_.empty()
                                              ? collab_note_revision_ : view.head});
    if (u.menu_item("Load Scene Note") && !view.scene.empty()) {
      collab_note_ = view.note;
      collab_note_scene_ = view.scene;
      collab_note_revision_ = view.head;
    }
    if (u.menu_item("Save Scene Note") && !view.scene.empty())
      send(Action::Note, {view.scene, collab_note_, collab_note_scene_ == view.scene && !collab_note_revision_.empty()
                                                    ? collab_note_revision_ : view.head});
    if (u.menu_item("Label Selected Object", nullptr, false, !object.empty())) send(Action::Label, {object, collab_note_});
    if (u.menu_item("Add Scene Pin") && !view.scene.empty()) {
      const std::string target = object.empty() ? strprintf("@%.9g,%.9g,%.9g", cam_.pivot.x, cam_.pivot.y, cam_.pivot.z) : object;
      send(Action::Pin, {target, collab_note_});
    }
    for (const auto &pin : view.pins) {
      const size_t end = pin.second.find('\n');
      const std::string target = pin.second.substr(0, end);
      const bool missing = !target.empty() && target[0] != '@' && !view.object_ids.count(target);
      label((missing ? "Unresolved: " : "Pin: ") + abbreviated(end == std::string::npos ? pin.second : pin.second.substr(end + 1)), true);
    }
    field("collab_attach", "Local file to share explicitly", collab_file_);
    if (u.menu_item("Share Attachment")) send(Action::Attachment, {collab_file_});
    for (const auto &file : view.attachments) {
      u.push_id(file.first.c_str());
      if (u.menu_item("Save " + abbreviated(file.second), nullptr, false, !collab_file_.empty()))
        send(Action::SaveAttachment, {file.first, collab_file_});
      u.pop_id();
    }
  });
  u.submenu("Shared Assets", u.px(480), [&] {
    label(std::to_string(view.assets) + " shared files", true);
    field("collab_asset", "File path relative to Assets", collab_file_);
    if (u.menu_item("Share Project Asset")) send(Action::ShareAsset, {collab_file_});
    if (u.menu_item("Install Missing Assets")) send(Action::InstallAssets);
  });
  if (!view.conflicts.empty()) {
    u.submenu("Resolve Conflicts", u.px(520), [&] {
      for (const auto &item : view.conflicts) {
        u.push_id(item.first.c_str());
        if (u.menu_item(item.first, nullptr, item.first == collab_conflict_key_)) collab_conflict_key_ = item.first;
        u.pop_id();
      }
      const auto conflict = view.conflicts.find(collab_conflict_key_);
      if (conflict == view.conflicts.end()) return;
      const bool note = conflict->first.compare(0, 6, "notes/") == 0;
      label("Base  " + conflict->second.base, true);
      label("Local  " + conflict->second.local);
      label("Incoming  " + conflict->second.remote);
      if (u.menu_item("Keep Local Version")) send(Action::Resolve, {conflict->first, "local"});
      if (u.menu_item("Keep Incoming Version")) send(Action::Resolve, {conflict->first, "remote"});
      if (u.menu_item("Keep Common Base")) send(Action::Resolve, {conflict->first, "base"});
      if (note) {
        field("collab_resolution", "Merged note", collab_resolution_);
        if (u.menu_item("Save Merged Note")) send(Action::Resolve, {conflict->first, "text", collab_resolution_});
      }
    });
  }
}

}  // namespace bl
