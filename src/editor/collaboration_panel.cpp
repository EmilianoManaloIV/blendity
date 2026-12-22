// SPDX-License-Identifier: GPL-2.0-or-later
#include "editor.h"
#include "editor_collaboration.h"
#include "../core/edit_epoch.h"
#include "../core/collab_transport.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace bl {
namespace {

// Describe the current replica. Admission, scoped grants and write checks stay with the worker.
std::string sharing_access(const collab::NetworkView &v) {
  if (v.joining) return "Joining. Waiting for the host.";
  if (v.restricted_copy)
    return v.role == "Guest" && v.peers ? "Filtered view. Only granted transforms can be edited." : "Filtered copy. Reconnect to request edits.";
  if (v.authority_enrolled && !v.authority_host) return "Backup. Waiting for host authority.";
  if (v.role == "Host") return "Host. Guest access depends on permissions.";
  if (v.role == "Guest") return v.peers ? "Guest. The host checks writes." : "Disconnected. Check the host before sharing.";
  return "Offline. No live connection.";
}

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

bool Editor::collaboration_view_only() const {
  return collab_base_ && collab_bound_scene_ == scene_.get() && collab_base_->restricted;
}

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
  if (version_control_mutating()) {
    Log::warn("Wait for Version Control before starting collaboration work.");
    return true;
  }
  if (!collaboration_)
    collaboration_ = std::make_unique<collab::EditorCollaboration>(
        std::filesystem::u8path(fs::join(project_root_, ".blendity-collaboration")),
        std::filesystem::u8path(fs::join(fs::parent(prefs_path_), "collaboration-identity")));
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
    const bool queued = operation == "open" ? send(Action::Open, {arg(2)}) : operation == "scene" ?
        send(Action::ChooseScene, {arg(2)}) :
        send(operation == "join" ? Action::Join : Action::JoinHosted, {arg(2), arg(3), arg(4), arg(5)});
    if (queued) {
      collab_follow_ = true;
      collab_initial_publication_ = false;
    }
  }
  else if (operation == "host-session") send(Action::StartHosting, {arg(2), "", arg(3), arg(4), arg(5), arg(6)});
  else if (operation.compare(0, 10, "authority-") == 0 || operation.compare(0, 6, "voter-") == 0)
    send(Action::Authority, std::vector<std::string>(args.begin() + 1, args.end()));
  else if (operation == "browse") send(Action::BrowseSessions, {arg(2)});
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

void Editor::draw_network(Recti r) {
  auto &u = ui_;
  const int pad = u.px(6);
  const int width = std::max(1, r.w - 2 * pad - u.px(12));
  const bool available = collab::PeerTransport::available();
  const bool busy = version_control_mutating();
  const auto view = available && !busy && collaboration_ ? collaboration_->network_view() : collab::NetworkView{};
  const bool offline = view.role.empty() || view.role == "Offline";
  const bool active = !offline || view.hosting || view.peers || view.pending_joins || view.joining;
  // A departing peer can shrink the scroll area between mouse-down and mouse-up.
  if (active) {
    if (u.button({r.x + pad, r.y + pad, width, u.row_h()}, "Disconnect"))
      collaboration_command({"collaboration", "offline"}, "");
    u.tooltip("Leave the network session and keep the local copy.");
    const int header = pad + u.row_h();
    r.y += header;
    r.h = std::max(0, r.h - header);
    if (!r.h) return;
  }
  const int offset = u.begin_scroll(u.id("network_scroll"), r, network_content_height_);
  int height = pad;
  const auto row = [&]() {
    Recti rect{r.x + pad, r.y - offset + height, width, u.row_h()};
    height += rect.h + u.px(3);
    return rect;
  };
  const auto message = [&](const std::string &value) {
    for (const auto &line : u.wrap_lines(value, width))
      u.label(row(), value.substr(line.first, line.second - line.first));
  };
  const auto field = [&](const char *id, const char *hint, std::string &value) {
    u.text_field(u.id(id), row(), value, nullptr, hint);
  };
  const auto command = [&](std::vector<std::string> args, const std::string &line = "") {
    collaboration_command(args, line);
  };
  const auto action = [&](const std::string &label, const char *hint, bool selected = false) {
    const bool clicked = u.button(row(), label, selected);
    u.tooltip(hint);
    return clicked;
  };
  if (!available) {
    message("LAN collaboration is unavailable in this build. Open a build with WebRTC support.");
  } else if (busy) {
    message("Wait for Version Control to finish before changing the network session.");
  } else {
    const Recti scope = row();
    const std::string name = view.role + (view.project.empty() ? "" : "  |  " + view.project);
    const std::string access = sharing_access(view);
    u.label(scope, name.empty() ? "Offline" : name, u.theme.text_bright);
    u.tooltip((name.empty() ? "Offline" : name) + "\n" + access);
    if (u.record_buttons) u.button_rects["network:project:" + view.project] = scope;
    if (!view.project.empty() || active) {
      const Recti permissions = row();
      u.label(permissions, access);
      u.tooltip(access);
      if (u.record_buttons) u.button_rects["network:access:" + access] = permissions;
    }
    if (!view.status.empty()) message(view.status);
    if (active) {
      message("Connected peers: " + std::to_string(view.peers));
      for (const auto &peer : view.connected_peers) message(peer);
    }
    if (view.hosting) {
      if (action("Create Session Link", "Generate a join link for this session."))
        if (!collaboration_->enqueue({collab::Action::IssueSessionInvite, {}, {}}))
          Log::warn("Collaboration queue is full");
      // A private editor invite can also be issued from the Collaboration dialog.
      // Only offer the link for this host mode, checking the code before the port and route.
      const auto session_end = view.session_link.find(':', sizeof("blendity:join:") - 1);
      const bool matching_link = session_end != std::string::npos &&
          (view.public_host ? view.session_link.compare(session_end, 8, ":public:") == 0 :
           view.session_passcode.empty() || view.session_link.compare(session_end, 10, ":passcode:") == 0);
      if (matching_link && action("Copy Session Link", "Copy this session's join link to the clipboard.") && u.clipboard_set)
        u.clipboard_set(view.session_link);
      if (!view.session_passcode.empty() && action("Copy Host Passcode", "Copy the passcode to share separately with participants.") && u.clipboard_set)
        u.clipboard_set(view.session_passcode);
    } else if (offline && !view.joining) {
      if (view.project.empty()) {
        field("network_name", "Shared project name", collab_project_name_);
        if (action("Create Shared Project", "Start a shared project using the name above."))
          command({"collaboration", "create"}, "collaboration create " + collab_project_name_);
        if (action("Open Local Shared Copy", "Reopen the shared project stored on this computer.")) command({"collaboration", "open"});
      } else if (!view.restricted_copy && (!view.authority_enrolled || view.authority_host)) {
        if (!view.authority_enrolled) field("network_seats", "Participant limit (2-8)", collab_seat_limit_);
        if (action("Host on LAN", "Offer this project on the local network with a passcode."))
          command({"collaboration", "host-session", collab_seat_limit_, "", "", "", "passcode"});
      }
      field("network_address", "Host IPv4 address (optional)", collab_lan_address_);
      if (action("Refresh Nearby Sessions", "Look for hosts on this network or at the address above.")) command({"collaboration", "browse", collab_lan_address_});
      for (const auto &[link, name] : view.nearby_sessions) {
        u.push_id(u.id(link.c_str()));
        if (action(name, "Select this session and fill in its join link.", collab_session_link_ == link)) {
          collab_session_link_ = link;
          collab_join_passcode_.clear();
        }
        u.pop_id();
      }
      field("network_link", "Session link", collab_session_link_);
      if (collab_session_link_.find(":passcode:") != std::string::npos)
        field("network_code", "Host passcode", collab_join_passcode_);
      if (pending_change_ || (!collab_base_ && scene_dirty_) || collab_dirty_ || collab_capture_serial_)
        message("Save the current scene before connecting.");
      else if (!collab_session_link_.empty() && action("Connect", "Join the selected host using the link and any required passcode."))
        command({"collaboration", "join-session", collab_session_link_, collab_lan_address_, "", collab_join_passcode_});
    }
  }
  u.end_scroll();
  if (network_content_height_ != height + pad) u.redraw = true;
  network_content_height_ = height + pad;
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
    field("collab_session_link", "Session link", collab_session_link_);
    if (collab_session_link_.find(":passcode:") != std::string::npos)
      field("collab_join_passcode", "Host passcode", collab_join_passcode_);
    field("collab_lan_address", "Host IPv4 address (optional)", collab_lan_address_);
    action("Find Nearby Sessions", {"collaboration", "browse", collab_lan_address_});
    action("Join Session", {"collaboration", "join-session", collab_session_link_, collab_lan_address_, collab_ice_, collab_join_passcode_});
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
  const auto view = std::make_shared<const collab::EditorView>(collaboration_->view());
  const auto send = [&](Action how, std::vector<std::string> args = {}) {
    if (!collaboration_->enqueue({how, std::move(args), {}})) Log::warn("Collaboration queue is full");
  };
  label((view->project.empty() ? "Local copy" : view->project) + "  ·  " + view->role + "  ·  " +
        std::to_string(view->peers) + (view->peers == 1 ? " peer" : " peers"));
  u.tooltip(view->project + "\n" + sharing_access(*view));
  label(sharing_access(*view), true);
  if (!view->status.empty()) label(abbreviated(view->status), true);
  const auto write_item = [view, &u](const char *text, const char *missing = nullptr) {
    const char *why = view->restricted_copy ? "Filtered copy. Ask the host for editor access to share this change." : missing;
    return u.menu_item(text, nullptr, false, !why, ui::Icon::None, why);
  };
  if (!view->restricted_copy) u.submenu("Host Succession", u.px(520), [=, &u] {
    auto &draft = collaboration_->authority_draft();
    const auto ordered = [&](const std::string &operation) {
      std::vector<std::string> args{operation};
      std::istringstream devices(draft.order);
      for (std::string fingerprint; devices >> fingerprint;) args.push_back(std::move(fingerprint));
      send(Action::Authority, std::move(args));
    };
    if (u.menu_item("Show Device Fingerprint")) send(Action::Authority, {"authority-id"});
    if (window_ && !view->device_fingerprint.empty() && u.menu_item("Copy Device Fingerprint"))
      set_clipboard(window_, view->device_fingerprint);
    field("voter_file", "Local setup or voter link file", draft.file);
    if (window_ && draft.file == view->authority_export_file && !view->authority_export_digest.empty() &&
        u.menu_item("Copy Export Digest"))
      set_clipboard(window_, view->authority_export_digest);
    field("voter_digest", "Independently confirmed digest", draft.digest);
    if (!view->authority_enrolled) {
      field("voter_order", "Backup fingerprints separated by spaces", draft.order);
      if (u.menu_item("Create Trusted Roster", nullptr, false, !view->project.empty() && !draft.order.empty()))
        ordered("authority-create");
      if (u.menu_item("Load Approved Setup", nullptr, false, !draft.file.empty() && !draft.digest.empty()))
        send(Action::Authority, {"authority-load", draft.file, draft.digest});
      return;
    }
    label(view->authority_host ? "This device has host authority." : "This device is waiting for host authority.", true);
    if (u.menu_item("Export Trusted Setup", nullptr, false, !draft.file.empty()))
      send(Action::Authority, {"authority-export", draft.file});
    field("voter_peer", "Other voter's fingerprint", draft.peer);
    const bool voter = std::find(view->voters.begin(), view->voters.end(), draft.peer) != view->voters.end();
    const bool file = voter && !draft.file.empty();
    if (u.menu_item("Create Voter Offer", nullptr, false, voter))
      send(Action::Authority, {"voter-offer", draft.peer, collab_ice_});
    if (u.menu_item("Export Offer or Answer", nullptr, false, file))
      send(Action::Authority, {"voter-export", draft.peer, draft.file});
    if (u.menu_item("Load Approved Offer", nullptr, false, file && !draft.digest.empty()))
      send(Action::Authority, {"voter-join", draft.peer, draft.file, draft.digest, collab_ice_});
    if (u.menu_item("Load Approved Answer", nullptr, false, file && !draft.digest.empty()))
      send(Action::Authority, {"voter-approve", draft.peer, draft.file, draft.digest});
    if (u.menu_item("Refresh Voter Status")) send(Action::Authority, {"voter-status"});
    if (view->authority_host) {
      field("voter_order", "Successor fingerprints in order", draft.order);
      if (u.menu_item("Apply Successor Order", nullptr, false, !draft.order.empty())) ordered("voter-rank");
      if (u.menu_item("Transfer Hosting", nullptr, false, voter)) send(Action::Authority, {"voter-transfer", draft.peer});
    }
  });
  if (collab_capture_failed_) {
    label("Local edit is still open. Save As keeps a separate copy.", true);
    if (u.menu_item("Retry Publishing Local Edit")) collab_capture_failed_ = false;
  }
  if (view->project.empty()) {
    field("collab_name", "Shared project name", collab_project_name_);
    action("Create Shared Project", {"collaboration", "create"}, "collaboration create " + collab_project_name_);
  }
  if (view->hosting) {
    label(std::to_string(view->peers + 1) + " of " + std::to_string(view->seats) + " seats used");
    if (view->pending_joins) label(std::to_string(view->pending_joins) + " pending joins", true);
    field("collab_seats", "Participant limit (2–8)", collab_seat_limit_);
    if (u.menu_item("Apply Participant Limit")) send(Action::SessionLimit, {collab_seat_limit_});
    const bool passcode_session = !view->session_passcode.empty();
    const bool advertised_session = passcode_session || view->public_host;
    if (u.menu_item(advertised_session ? "Create Session Link" : "Create Private Join Link"))
      send(Action::IssueSessionInvite);
    if (advertised_session && view->permissions.empty() && u.menu_item("Create Private Editor Link"))
      send(Action::IssueSessionInvite, {"editor"});
    if (!view->session_link.empty() && u.menu_item(advertised_session ? "Copy Session Link" : "Copy Private Join Link") && window_)
      set_clipboard(window_, view->session_link);
    if (passcode_session && u.menu_item("Copy Host Passcode") && window_)
      set_clipboard(window_, view->session_passcode);
    if (u.menu_item(passcode_session ? "Rotate Passcode" : "Revoke Pending Invitations"))
      send(Action::RevokeSessionInvites);
    if (passcode_session && u.menu_item("Revoke Pending Editor Links"))
      send(Action::RevokeSessionInvites, {"editor"});
    u.submenu("Permissions", u.px(440), [=, &u] {
      field("permission_folder", "Folder path relative to Assets", collab_permission_folder_);
      const std::string object = key_for_object(*view, active_);
      const std::string target = collab_permission_folder_.empty() ? object : collab_permission_folder_;
      const std::string scope = collab_permission_folder_.empty() ? "object" : "folder";
      if (target.empty()) {
        label("Select a shared object or enter a folder path.", true);
        return;
      }
      label(scope == "folder" ? "Folder rule" : "Selected object rule", true);
      const auto rule_menu = [=, &u](const char *name, const std::string &kind, const std::string &subject) {
        u.submenu(name, u.px(260), [=, &u] {
          static const char *ranks[] = {"Hidden", "View", "Read", "Write"};
          for (size_t i = 0; i < 4; ++i)
            if (u.menu_item(ranks[i])) send(Action::Permission, {kind, subject, scope, target, std::to_string(i)});
          if (u.menu_item("Inherit Permission")) send(Action::Permission, {kind, subject, scope, target, ""});
        });
      };
      rule_menu("Editors", "role", "editor");
      rule_menu("Viewers", "role", "viewer");
      for (const auto &[identity, name] : view->participants)
        rule_menu(name.c_str(), "member", identity);
    });
  }
  else if (view->role == "Offline") {
    if (view->restricted_copy)
      action("Open Original Shared Copy", {"collaboration", "open", "original"});
    if (!view->restricted_copy && !view->project.empty() && (!view->authority_enrolled || view->authority_host)) {
      if (view->authority_enrolled)
        label("Committed participant limit " + std::to_string(view->seats), true);
      else field("collab_seats", "Participant limit (2–8)", collab_seat_limit_);
      u.submenu("Hosting Connection Options", u.px(480), [=, &u] {
        field("collab_advertised", "Reachable host IPv4 address", collab_advertised_address_);
        field("collab_rendezvous", "HTTPS rendezvous origin", collab_rendezvous_url_);
      });
      action("Host Session", {"collaboration", "host-session", collab_seat_limit_, collab_ice_,
                               collab_advertised_address_, collab_rendezvous_url_});
      action("Host Public with Passcode", {"collaboration", "host-session", collab_seat_limit_, collab_ice_,
                                            collab_advertised_address_, collab_rendezvous_url_, "passcode"});
      action("Host Public", {"collaboration", "host-session", collab_seat_limit_, collab_ice_,
                              collab_advertised_address_, collab_rendezvous_url_, "public"});
    }
    for (const auto &[link, name] : view->nearby_sessions) {
      u.push_id(u.id(link.c_str()));
      if (u.menu_item(name.c_str())) {
        collab_session_link_ = link;
        collab_join_passcode_.clear();
      }
      u.pop_id();
    }
    join_section();
  }
  if (!view->hosting) {
  field("collab_ice", "Optional STUN or TURN address", collab_ice_);
  action("Create Peer Invite", {"collaboration", "offer", collab_ice_});
  u.submenu("Local Network", u.px(480), [=, &u] {
    action("Advertise on LAN", {"collaboration", "listen"});
    field("collab_lan_address", "Local host IPv4 address, or leave blank", collab_lan_address_);
    action("Find Local Host", {"collaboration", "discover", collab_lan_address_});
    if (!view->lan_invite.empty() && u.menu_item("Use Received LAN Invite")) collab_invite_ = view->lan_invite;
  });
  field("collab_offer", "Remote offer or answer", collab_invite_);
  field("collab_digest", "Confirmed sender digest", collab_digest_);
  action("Join Shared Project", {"collaboration", "join", collab_invite_, collab_digest_, collab_ice_});
  action("Approve Peer Answer", {"collaboration", "approve", collab_invite_, collab_digest_});
  if (!view->invite.empty()) {
    if (u.menu_item("Copy Offer or Answer") && window_) set_clipboard(window_, view->invite);
    if (u.menu_item("Copy Invite Digest") && window_) set_clipboard(window_, view->digest);
  }
  }
  action("Work Offline", {"collaboration", "offline"});
  if (view->project.empty()) return;
  if (view->restricted_copy) label("Filtered shared copy", true);

  u.submenu("Scrum Board", u.px(500), [this] {
    const auto snapshot = collaboration_->view();
    collab::draw_board(ui_, collaboration_->board_draft(), snapshot.board, snapshot.scenes, snapshot.head,
                       snapshot.board_can_edit && !snapshot.busy,
                       [this](std::vector<std::string> args) {
                         if (!collaboration_->enqueue({collab::Action::Board, std::move(args), {}}))
                           Log::warn("Collaboration queue is full");
                       },
                       [this](const std::string &scene) {
                         collaboration_command({"collaboration", "scene", scene}, {});
                       });
  });

  u.submenu("Shared Scenes", u.px(360), [=, &u] {
    if (write_item("Publish Current Scene as New")) collaboration_command({"collaboration", "addscene"}, {});
    for (const auto &entry : view->scenes) {
      u.push_id(entry.first.c_str());
      if (u.menu_item(entry.second, nullptr, entry.first == view->scene))
        collaboration_command({"collaboration", "scene", entry.first}, {});
      u.pop_id();
    }
  });

  u.submenu("Shared Notes and Labels", u.px(480), [=, &u] {
    const std::string object = key_for_object(*view, active_);
    const auto current = view->labels.find(object);
    if (current != view->labels.end()) label(abbreviated(current->second));
    field("collab_note", "Note, label or pinned comment", collab_note_);
    if (u.menu_item("Load Project Note")) {
      collab_note_ = view->project_note;
      collab_note_scene_.clear();
      collab_note_revision_ = view->head;
    }
    if (write_item("Save Project Note"))
      send(Action::Note, {"", collab_note_, collab_note_scene_.empty() && !collab_note_revision_.empty()
                                              ? collab_note_revision_ : view->head});
    if (u.menu_item("Load Scene Note") && !view->scene.empty()) {
      collab_note_ = view->note;
      collab_note_scene_ = view->scene;
      collab_note_revision_ = view->head;
    }
    if (write_item("Save Scene Note", view->scene.empty() ? "Open a shared scene first." : nullptr))
      send(Action::Note, {view->scene, collab_note_, collab_note_scene_ == view->scene && !collab_note_revision_.empty()
                                                    ? collab_note_revision_ : view->head});
    if (write_item("Label Selected Object", object.empty() ? "Select a shared object first." : nullptr)) send(Action::Label, {object, collab_note_});
    if (write_item("Add Scene Pin", view->scene.empty() ? "Open a shared scene first." : nullptr)) {
      const std::string target = object.empty() ? strprintf("@%.9g,%.9g,%.9g", cam_.pivot.x, cam_.pivot.y, cam_.pivot.z) : object;
      send(Action::Pin, {target, collab_note_});
    }
    for (const auto &pin : view->pins) {
      const size_t end = pin.second.find('\n');
      const std::string target = pin.second.substr(0, end);
      const bool missing = !target.empty() && target[0] != '@' && !view->object_ids.count(target);
      label((missing ? "Unresolved: " : "Pin: ") + abbreviated(end == std::string::npos ? pin.second : pin.second.substr(end + 1)), true);
    }
    field("collab_attach", "Local file to share explicitly", collab_file_);
    if (write_item("Share Attachment", collab_file_.empty() ? "Enter the local file to share." : nullptr)) send(Action::Attachment, {collab_file_});
    for (const auto &file : view->attachments) {
      u.push_id(file.first.c_str());
      if (u.menu_item("Save " + abbreviated(file.second), nullptr, false, !collab_file_.empty()))
        send(Action::SaveAttachment, {file.first, collab_file_});
      u.pop_id();
    }
  });
  u.submenu("Shared Assets", u.px(480), [=, &u] {
    label(std::to_string(view->assets) + " shared files", true);
    field("collab_asset", "File path relative to Assets", collab_file_);
    if (write_item("Share Project Asset", collab_file_.empty() ? "Enter an asset path to share." : nullptr)) send(Action::ShareAsset, {collab_file_});
    if (u.menu_item("Install Missing Assets")) send(Action::InstallAssets);
  });
  if (!view->conflicts.empty()) {
    u.submenu("Resolve Conflicts", u.px(520), [=, &u] {
      for (const auto &item : view->conflicts) {
        u.push_id(item.first.c_str());
        if (u.menu_item(item.first, nullptr, item.first == collab_conflict_key_)) collab_conflict_key_ = item.first;
        u.pop_id();
      }
      const auto conflict = view->conflicts.find(collab_conflict_key_);
      if (conflict == view->conflicts.end()) return;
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
