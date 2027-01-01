// SPDX-License-Identifier: GPL-2.0-or-later
// Window > Live Link and the console's `livelink` (task 0172, ADR 0055): start and stop the server, see who is
// connected and what went out. The link itself is livelink.cpp.
//
// Task 0274 (ADR 0086): Live Link starts with Blendity (a preference, on by default), and while it listens a discovery
// file - ~/.blendity/livelink.json, beside the preferences - says where, so a bridge in Blender, Unity, Godot or Unreal
// connects without a port typed and finds it again after Blendity restarts. Port 40100 taken: the next free of
// 40100-40109.
#include "ll125/ll125_session.h"
#include "hub_recovery.h"
#include "history_session.h"
#include "history_delivery.h"
#include <filesystem>
#include "editor.h"
#include "saved_link.h"
#include "export_session.h"
#include "artist126/capabilities/a126_capabilities_exchange.h"
#include "../core/hash.h"
#include "../core/history_budget.h"
#include "../core/net.h"
#include "../scene/blockout_piece_stack.h"
#include "../scene/link_instances.h"
#include "../scene/link_update.h"
#include "artist126/lighting/a126_lighting_policy.h"
#include "ll125/ll125_diagnostics.h"
#include "ll125/ll125_streaming.h"
#include <cmath>
#include <type_traits>
#include <utility>
#include <functional>
#include <thread>
#include <sstream>
#if __has_include("ll125/ll125_monitor.h")
#include "ll125/ll125_monitor.h"
#endif
#if __has_include("ll125/ll125_review_ui.h")
#include "ll125/ll125_review_ui.h"
#endif

#include "../core/json.h"
#include "../core/releases.h"

#include <algorithm>
#include <cstdlib>
#include <ctime>

#ifdef _WIN32
#include <process.h>
#define BL_GETPID _getpid
#else
#include <unistd.h>
#define BL_GETPID getpid
#endif

namespace bl {

namespace {
// Keep partial stacks usable while 1071 adds the editor adapter.
template<class T, class = void> struct JoinedSender : std::false_type {};
template<class T> struct JoinedSender<T, std::void_t<decltype(std::declval<T &>().review())>> : std::true_type {};

template<class T> ll125::ReviewProject *review_for(T &sessions) {
  if constexpr (JoinedSender<T>::value) return sessions.review();
  return nullptr;
}

template<class T> void bind_editor(T &sessions, Editor *editor, const std::string &dir) {
  if constexpr (JoinedSender<T>::value) sessions.editor_context(editor, dir);
}

template<class T> std::string peer_app(const T &peer) {
  return to_lower(peer.app.substr(0, peer.app.find(' ')));
}

void preset_region(ll125::Workspace &ws, ui::Context &u, ui::Layout &lay, Scene &scene,
                   GameObject *active, const std::function<void(const std::string &)> &text) {
  auto &p = ws.draft;
  text("Supplemental assets: " + p.scope + ". Dependencies and global lighting can cross regions.");
  auto choose = [&](const char *label, const char *mode, uint64_t id) {
    if (!u.button(lay.row(), label, !ws.reselect_root && p.scope == mode && p.scope_id == id)) return;
    ws.reselect_root = false;
    p.scope = mode;
    p.scope_id = id;
  };
  choose("Whole scene", "scene", 0);
  choose("Follow selection", "selected", 0);
  choose("Visible renderers", "visible", 0);
  if (p.scope == "visible") text("Active, enabled renderers, including those outside the camera.");
  if (p.scope == "room" || p.scope == "collection") {
    const auto *root = scene.find(p.scope_id);
    text("Root in this scene: " + std::to_string(p.scope_id) + (root ? " " + root->name : " (missing)"));
  }
  if (active) {
    text("Use " + active->name + " and its descendants");
    choose("Room root", "room", active->id);
    choose("Collection root", "collection", active->id);
    if (u.button(lay.row(), "Cell at Selection")) {
      const auto pos = active->world_position();
      const double x = std::floor(pos.x / 32.0), z = std::floor(pos.z / 32.0);
      if (std::abs(x) <= 1000000 && std::abs(z) <= 1000000) {
        ws.cell_x = static_cast<int>(x);
        ws.cell_z = static_cast<int>(z);
        ws.reselect_root = false;
        p.scope = "cell";
        p.scope_id = ll125::streaming::cell_id(ws.cell_x, ws.cell_z);
      } else ws.notice = "Selection outside the supported grid.";
    }
  } else text("Select a hierarchy object to choose a room or collection.");
  choose("Grid cell", "cell", ll125::streaming::cell_id(ws.cell_x, ws.cell_z));
  if (p.scope != "cell") return;
  text("Cell X (32 world units)");
  bool changed = u.int_field(u.id("cell_x"), lay.row(), ws.cell_x, -1000000, 1000000);
  text("Cell Z");
  changed |= u.int_field(u.id("cell_z"), lay.row(), ws.cell_z, -1000000, 1000000);
  if (changed) p.scope_id = ll125::streaming::cell_id(ws.cell_x, ws.cell_z);
}

template<class T, class P>
void show_session(T &sessions, const P &peer, ll125::Workspace &ws, ui::Context &u, ui::Layout &lay,
                  Scene &scene, GameObject *active, bool unique, bool writable, const std::function<bool()> &can_save) {
  auto text = [&](const std::string &s) {
    for (const auto &line : u.wrap_lines(s, std::max(1, lay.area.w - u.px(6))))
      u.label(lay.row(), s.substr(line.first, line.second - line.first));
  };
  u.push_id(peer.binding.session.c_str());
  text(peer.binding.peer + (peer.offer.ready ? " - ready" : " - busy"));
  text("Session " + peer.binding.session);
  text(std::to_string(peer.depth) + " jobs, " + std::to_string(peer.bytes) + " B staged");
  if constexpr (JoinedSender<T>::value) {
    text(std::to_string(peer.applied) + " applied, " + std::to_string(peer.rejected) +
         " rejected, " + std::to_string(peer.pending) + " awaiting receipt");
    const auto &atlas = sessions.last_atlas_export(peer.client, peer.binding);
    if (!atlas.empty()) text(atlas);
    if (peer.bake_pending) text("Atlas awaiting receipt " + std::to_string(peer.bake_pending));
    if (peer.transport) {
      const auto *monitor = sessions.monitor(peer.client);
      if (monitor && ll125::matches(monitor->binding(), peer.binding)) {
        text("Staged transfers only. Legacy sync continues.");
        const auto action = ll125::monitor::draw_monitor(u, lay, monitor, nullptr, false);
        if (action == ll125::monitor::Action::Pause || action == ll125::monitor::Action::Resume)
          ws.transfer(sessions, peer, action == ll125::monitor::Action::Pause);
      }
    }
  }
  if (!peer.transport) text("Staged transfers unavailable.");
  if (!unique) text("Duplicate peer ID. Project presets disabled.");
  if (unique && writable && peer.offer.ready && !ws.token.empty() && peer.binding.scene == ws.token) {
    if (u.button(lay.row(), "Load Preset")) ws.preset(peer, false);
    if (ws.editing(peer)) {
      text("Draft filters for extensions. Apply again after reconnecting.");
      preset_region(ws, u, lay, scene, active, text);
      text("Extension categories. Probe placement also requires lights and receiver support.");
      for (const std::string key : {"assets", "lights", "probes", "materials", "atlas", "edits"}) {
        auto &p = ws.draft;
        if (!u.button(lay.row(), key, p.allows(key))) continue;
        if (p.allows(key)) {
          if (p.include.size() == 1 && p.include.count(key)) {
            ws.notice = "Enable another category before removing the last included category.";
            continue;
          }
          p.include.erase(key);
          p.exclude.insert(key);
        } else {
          p.exclude.erase(key);
          if (!p.include.empty()) p.include.insert(key);
        }
      }
      text("Renderer preference only");
      u.text_field(u.id("renderer"), lay.row(), ws.draft.renderer);
      text("Quality preference only");
      u.text_field(u.id("quality"), lay.row(), ws.draft.quality);
      text("Zero inherits. Limits exclude control messages, descriptors, bake preparation and working memory.");
      text("Asset and atlas comparison CPU duty (%)");
      u.int_field(u.id("cpu"), lay.row(), ws.draft.cpu_percent, 0, 100);
      text("Queue and asset cache (MiB, half each, up to 64 MiB each)");
      u.int_field(u.id("memory"), lay.row(), ws.draft.memory_mib, 0);
      text("Framed chunks (KiB/s)");
      u.int_field(u.id("bandwidth"), lay.row(), ws.draft.bandwidth_kib_s, 0);
      if (u.button(lay.row(), "Save Preset") && can_save()) ws.preset(peer, true);
      const auto reason = ws.preset_blocker(peer, scene);
      if (!reason.empty()) text(reason);
      else if (u.button(lay.row(), "Apply to Session")) ws.apply_preset(sessions, peer, scene);
    }
  }
  std::vector<ll125::DiagnosticRequest> requests;
  for (const std::string key : {"transport", "ack", "assets", "lights", "probes", "materials", "atlas", "edits"}) {
    ll125::DiagnosticRequest request;
    request.feature = key;
    requests.push_back(request);
    text(key + (ll125::check(peer.offer, key, 1).supported ? " v1 offered" : " v1 unavailable"));
  }
  text("Renderer unverified. Offers do not establish visual fidelity.");
  if (u.clipboard_set && u.button(lay.row(), "Copy Diagnostics")) {
    const auto rows = ll125::diagnose(peer.offer, ll125::LookProfile::Unknown, false, requests);
    u.clipboard_set(ll125::export_diagnostics(rows));
  }
  u.pop_id();
}

std::optional<link_instances::Mode> instance_controls(ui::Context &u, ui::Layout &lay,
                                                     const std::string &key, link_instances::Mode mode) {
  using link_instances::Mode;
  if (mode == Mode::Unlinked) return std::nullopt;
  u.push_id(key.c_str());
  const bool frozen = mode == Mode::Frozen;
  const bool toggle = u.button(lay.row(), frozen ? "Resume Following" : "Freeze Copy");
  u.tooltip(frozen ? "Use the latest linked mesh again." : "Keep this copy's current geometry.");
  const bool unlink = u.button(lay.row(), "Unlink Copy Permanently");
  u.tooltip("Keep this copy and stop future linked updates in all paired destinations.");
  u.pop_id();
  if (unlink) return Mode::Unlinked;
  if (toggle) return frozen ? Mode::Follow : Mode::Frozen;
  return std::nullopt;
}

std::string lighting_owner(const ll125::Workspace &ws, uint64_t id) {
  return ws.token.empty() || !id ? std::string() : ws.token + "_" + std::to_string(id);
}

bool allow_source_atlas(const artist126::settings::Store &store, const ll125::Workspace &ws, uint64_t id) {
  using artist126::settings::Scope;
  using namespace artist126::lighting;
  const auto owner = lighting_owner(ws, id);
  const auto project = parse_policy(store.get(Scope::Project, "", "lighting"));
  std::optional<Policy> object;
  if (!owner.empty() && store.has_override(Scope::Object, owner, "lighting")) {
    object = parse_policy(store.get(Scope::Object, owner, "lighting"));
    if (!object) return false;
  }
  return project && resolve(*project, object, {false, true}).transfer;
}

template<class T, class P>
void atlas_control(T &sessions, const P &peer, ll125::Workspace &ws, ui::Context &u, ui::Layout &lay,
                   Scene &scene, const LightingData &data, bool current,
                   const artist126::settings::Store &store, std::string_view raw_project) {
  if constexpr (JoinedSender<T>::value) {
    if (!current || peer.bake_pending || !peer.transport || !peer.persistent || peer.binding.scene != ws.token ||
        !sessions.allows(peer.client, peer.binding, "atlas", 1) ||
        !sessions.allows(peer.client, peer.binding, "ack", 1)) return;
    u.push_id(peer.binding.session.c_str());
    const bool submit = u.button(lay.row(), "Send Scene Atlas");
    u.tooltip("Stage all current Blendity pages. The receiver must verify geometry and protect local lighting.");
    u.pop_id();
    if (!submit) return;
    // Read the profiles at explicit submit, including edits made in another Hub window.
    export_session::Session settings;
    if (!export_session::load(settings, raw_project)) {
      ws.notice = "Check project and export profiles. Previous lighting kept.";
      return;
    }
    const auto rows = link127::report([&](const char *feature, int version) {
      return sessions.allows(peer.client, peer.binding, feature, version);
    }, false);
    ll125::BakeRequest request;
    request.lightmap = export_session::effective(settings, peer.app, {}, rows).lightmap;
    if (data.entries.empty() || scene.lighting.padding < 0) {
      ws.notice = "No eligible baked owners or invalid atlas padding.";
      return;
    }
    for (const auto &entry : data.entries) {
      const auto *object = scene.find(entry.first);
      const auto owner = object ? link_update::placement(*object) : 0;
      if (!allow_source_atlas(store, ws, entry.first) ||
          (owner && owner != entry.first && !allow_source_atlas(store, ws, owner))) {
        ws.notice = "This shared atlas includes Engine lighting. Bake it in the destination or change the object policy.";
        return;
      }
      if (entry.second.tri_uv.empty() || entry.second.page < 0 || size_t(entry.second.page) >= data.pages.size()) {
        ws.notice = "Missing baked UVs or page. Regenerate lighting first.";
        return;
      }
    }
    request.ready = request.static_gi = request.current = request.atlas = request.uv2 = true;
    request.shader = request.composition = true;  // atlas v1 receiver checks these before applying
    request.direction = sessions.allows(peer.client, peer.binding, "direction", 1);
    request.mask = sessions.allows(peer.client, peer.binding, "mask", 1);
    request.flags = (data.dir_pages.empty() ? 0u : 1u) | (data.mask_pages.empty() ? 0u : 2u);
    request.width = data.pages.front().width;
    request.height = data.pages.front().height;
    const auto plan = ll125::plan_bake(request);
    if (plan.route != ll125::BakeRoute::Import) {
      ws.notice = plan.reason;
      return;
    }
    ws.notice = sessions.submit_bake(peer.client, peer.binding, scene, data, request,
                                     scene.lighting.texels_per_unit, scene.lighting.padding);
    if (ws.notice.empty()) ws.notice = "Atlas checked. See pending receipts for changes.";
  }
}

template<class T, class P>
void show_sessions(T &sessions, const std::vector<P> &peers, ll125::Workspace &ws,
                   ui::Context &u, ui::Layout &lay, bool writable, Scene &scene, GameObject *active,
                   const LightingData &data, bool current, const artist126::settings::Store &store,
                   std::string_view raw_project, const std::function<bool()> &can_save) {
  if (!ws.preset_session.empty() && std::none_of(peers.begin(), peers.end(), [&](const auto &p) {
        return ws.editing(p);
      })) {
    ws.preset_session.clear();
    ws.notice = "Preset session ended. Reload for the new connection.";
  }
  for (const auto &peer : peers) {
    if constexpr (JoinedSender<T>::value) {
      if (peer_app(peer) != to_lower(ws.apps[ws.active])) continue;
      if (!ll125::matches(peer.binding, peer.binding)) {
        u.label(lay.row(), "Session inactive. Reconnect the bridge.");
        continue;
      }
      const auto features = artist126::capabilities::list(peer.offer);
      std::string offered, unavailable;
      size_t count = 0;
      for (const auto &row : features) {
        if (row.decision.supported) {
          if (!offered.empty()) offered += ", ";
          offered += row.name;
          ++count;
        } else {
          unavailable += "\n" + std::string(row.name) + " - " + row.decision.reason;
        }
      }
      u.label(lay.row(), "Bridge features " + std::to_string(count) + " / " + std::to_string(features.size()));
      const auto details = (offered.empty() ? std::string("No 1.2.6 features offered") : "Available - " + offered)
                         + (unavailable.empty() ? std::string() : "\nUnavailable" + unavailable);
      u.tooltip(details.c_str());
    } else {
      u.label(lay.row(), "Sender session details unavailable");
      return;
    }
    const bool unique = std::count_if(peers.begin(), peers.end(), [&](const auto &p) {
      return p.binding.peer == peer.binding.peer;
    }) == 1;
    show_session(sessions, peer, ws, u, lay, scene, active, unique, writable, can_save);
    if (unique && writable) atlas_control(sessions, peer, ws, u, lay, scene, data, current, store, raw_project);
  }
}

constexpr int kPortTries = 10;  // 40100-40109: the bridges' discovery file says which
}

std::string Editor::livelink_discovery_path() const { return fs::join(fs::parent(prefs_path_), "livelink.json"); }

/* Where the bridges look: the protocol, the port, this process and its scene. */
void Editor::livelink_write_discovery() {
  if (!livelink_ || !livelink_->running()) return;
  JsonWriter w;
  w.obj().key("protocol").str(livelink::kProtocol).key("port").integer(livelink_->port()).key("pid").integer((int64_t)BL_GETPID());
  w.key("app").str("Blendity").key("version").str(releases::version());
  w.key("scene").str(scene_ && !scene_->path.empty() ? fs::stem(scene_->path) : std::string("Untitled"));
  // Publish a local pairing offer only for an editable, saved project scene.
  // Project, branch and scene IDs are checked again during the handshake.
  if (scene_ && !scene_->path.empty() && !project_root_.empty() &&
      fs::exists(fs::join(project_root_, "Blendity.project")) && !playing_ &&
      !collaboration_view_only() && !version_control_save_blocked() &&
      branch_gate_.state() == artist126::branch::State::Live) {
    auto &ws = livelink_workspace_;
    ws.scope(project_root_, scene_->path, scene_ident_);
    if (ws.enable_identity()) {
      livelink_->revision_context(fs::join(fs::parent(prefs_path_), "ll126-revisions"), project_root_,
                                  scene_->path, ws.token, scene_ident_);
      if (!livelink_->running()) return;
      const auto code = livelink_->enable_pairing();
      if (!code.empty()) {
        w.key("pair126").str(code);
        const auto found = history_engine_folders_.find(net::sha256(project_root_));
        if (found != history_engine_folders_.end() && !history_engine_path_.empty() && history_engine_project_ == project_root_)
          w.key("unityProject").str(forward_slashes(found->second));
      }
    }
  }
  w.key("inbox").str(forward_slashes(snapshot_inbox()));  // (round 374: where a bridge's Send to Blendity writes)
  w.key("started").integer((int64_t)std::time(nullptr)).end();
  const std::string path = livelink_discovery_path(), tmp = path + ".tmp";
  livelink_discovery_ = fs::write_file(tmp, w.out + "\n");  // (whole, then in its place: a bridge never reads half a file)
  if (livelink_discovery_) fs::remove_file(path), livelink_discovery_ = fs::move(tmp, path);
  if (!livelink_discovery_) Log::warn("Live Link: couldn't write %s - bridges need their port typed", livelink_discovery_path().c_str());
}

/* Removed when it is this process's: another Blendity started since owns the file now. */
void Editor::livelink_remove_discovery() {
  if (!livelink_discovery_) return;
  livelink_discovery_ = false;
  std::string text;
  if (!fs::read_file(livelink_discovery_path(), text)) return;
  JsonParser p{text.data(), text.data() + text.size()};
  const Json j = p.value();
  if (j["pid"].integer() != (int)BL_GETPID()) return;
  fs::remove_file(livelink_discovery_path());
}

void Editor::clear_livelink_session_ui() {
  if (livelink_workspace_.loading) livelink_workspace_.loading->cancel = true;
  livelink_workspace_.capture_notice.clear();
  livelink_workspace_.preset_session.clear();
  livelink_workspace_.confirm_bake = false;
  livelink_workspace_.notice.clear();
#if __has_include("ll125/ll125_bake_ui.h")
  livelink_bake_ui_ = {};
#endif
#if __has_include("ll125/ll125_compare_ui.h")
  comparison_ = {};
#endif
}

bool Editor::livelink_start(int port) {
  // Explicit starts (including headless commands) can skip startup preferences.
  restore_branch_review();
  if (branch_gate_.state() != artist126::branch::State::Live) {
    livelink_error_ = "Review the branch in Version Control before restarting Live Link.";
    return false;
  }
  clear_livelink_session_ui();
  livelink_names_.clear();
  livelink_connections_ = 0;
  if (!livelink_) livelink_ = std::make_unique<livelink::Link>();
  livelink_remove_discovery();  // (a restart on another port: the old file goes first)
  std::string err;
  const bool range = port >= livelink::kDefaultPort && port < livelink::kDefaultPort + kPortTries;
  const int last = range ? livelink::kDefaultPort + kPortTries - 1 : port;
  int tried = port;
  bool ok = livelink_->start(tried, &err);
  while (!ok && tried < last) ok = livelink_->start(++tried, &err);
  if (!ok) {
    livelink_error_ = err;
    Log::warn("Live Link: couldn't listen on port %d%s: %s", port, range && port != last ? strprintf("-%d", last).c_str() : "", err.c_str());
    return false;
  }
  livelink_requested_port_ = port;  // Reconnect preserves port 0 and the discovery range.
  livelink_error_.clear();
  livelink_note_ = tried != port ? strprintf("Port %d was taken: listening on %d (the bridges read it from the discovery file).", port, tried) : std::string();
  livelink_write_discovery();
  Log::info("Live Link: listening on 127.0.0.1:%d (%s); bridges in Blender, Unity, Godot or Unreal connect there", livelink_->port(),
            livelink::kProtocol);
  return true;
}

void Editor::livelink_stop() {
  recovery_.reset();
  clear_livelink_session_ui();
  livelink_remove_discovery();
  if (!livelink_ || !livelink_->running()) return;
  livelink_->stop();
  livelink_note_.clear();
  Log::info("Live Link: stopped");
}

/* At start: on unless the preference is off; a check or a test only when asked (BLENDITY_LIVELINK_AUTOSTART=1). */
void Editor::livelink_autostart() {
  restore_branch_review();
  if (branch_ticket_) return;
  const char *env = std::getenv("BLENDITY_LIVELINK_AUTOSTART");
  const bool asked = env && std::atoi(env) != 0;
  if (headless_ && !asked) return;
  if (!livelink_autostart_ && !asked) return;
  livelink_start(livelink_port_);
}

bool Editor::livelink_pref(const std::string &k, const std::string &v) {
  if (k.rfind("history_engine_", 0) == 0) {
    const auto id = k.substr(sizeof("history_engine_") - 1);
    if (id.size() != 64 || id.find_first_not_of("0123456789abcdef") != std::string::npos) return true;
    history_engine_folders_[id] = v;
    if (id == net::sha256(project_root_)) {
      history_engine_project_ = project_root_;
      history_engine_path_ = history_engine_directory(project_root_, v);
    }
    return true;
  }
  if (k == "livelink_autostart") return livelink_autostart_ = std::atoi(v.c_str()) != 0, true;
  if (k == "livelink_port") return livelink_port_ = std::max(0, std::min(65535, std::atoi(v.c_str()))), true;
  if (k == "blender_path") return blender_path_ = v, true;  // (round 374)
  return false;
}

std::string Editor::livelink_prefs_text() const {
  std::string folders;
  for (const auto &item : history_engine_folders_)
    folders += "history_engine_" + item.first + "=" + item.second + "\n";
  return folders + strprintf("livelink_autostart=%d\nlivelink_port=%d\n", livelink_autostart_ ? 1 : 0, livelink_port_) + (blender_path_.empty() ? "" : "blender_path=" + blender_path_ + "\n");
}

bool Editor::linked_lighting_transfer(uint64_t owner) const {
  return artist_ready_[0] && allow_source_atlas(artist_project_, livelink_workspace_, owner);
}

bool Editor::linked_scene_bake_allowed() {
  bool allowed = true;
  scene_->for_each([&](GameObject &g) {
    if (!allowed || !g.active_in_hierarchy()) return;
    auto *mesh = g.get<MeshRenderer>();
    auto *light = g.get<Light>();
    if ((light && light->enabled && light->mode != 0) ||
        (mesh && mesh->enabled && mesh->contribute_gi && mesh->show_in_renders) ||
        g.probe_group() || g.get<ReflectionProbeComponent>() || g.get<LightVolumeComponent>() || g.get<ProbeVolume>())
      allowed = linked_lighting_transfer(g.id);
  });
  if (!allowed) livelink_workspace_.notice = "This scene includes Engine lighting. Bake it in the destination.";
  return allowed;
}

void Editor::poll_linked_bake() {
  using artist126::settings::Scope;
  using namespace artist126::lighting;
  if (!scene_) return;
  if (livelink_ && livelink_->running()) {
    if (livelink_discovery_ && (livelink_workspace_.path != scene_->path ||
        livelink_workspace_.generation != scene_ident_ || livelink_workspace_.project != project_root_))
      livelink_write_discovery();
    livelink_workspace_.scope(project_root_, scene_->path, scene_ident_);
  }
  const auto &ws = livelink_workspace_;
  if (!livelink_ || !livelink_->running()) {
    linked_approval_ = 0;
    auto_generate_step();
    return;
  }
  settle_since_ = 0;
  // Falling back to Auto Generate without a linked policy could bypass
  // Manual timing or an Engine override.
  if (!artist_ready_[0] || ws.token.empty()) {
    linked_approval_ = 0;
    linked_initial_ = false;
    return;
  }
  if (linked_scene_ != scene_ident_) {
    linked_scene_ = scene_ident_;
    linked_empty_view_ = linked_empty_key_ = 0;
    linked_initial_ = false;
    linked_bakes_ = {};
    linked_key_ = linked_revision_ = linked_active_ = linked_approval_ = 0;
  }
  if (bake_job_ || baking_ || playing_ || interacting() || collaboration_view_only() || unity_lighting_job_ ||
      !scene_->lighting.baked_gi || lighting_from_unity_) return;
  if (lighting_data_.empty()) {
    const auto view = scene_render_hash() ^ hash_reflect([this](Reflector &r) { scene_->lighting.reflect(r); }) * 31;
    if (!linked_empty_key_ || linked_empty_view_ != view) {
      linked_empty_view_ = view;
      linked_empty_key_ = lightmap_scene_key();
      linked_initial_ = false;
      scene_->for_each([&](GameObject &g) {
        auto *mesh = g.get<MeshRenderer>();
        if (mesh && mesh->enabled && mesh->contribute_gi && mesh->show_in_renders && !mesh->receive_gi &&
            g.active_in_hierarchy() && !blockout_uses_as_piece(g)) linked_initial_ = true;
      });
    }
  } else {
    linked_empty_key_ = 0;
    linked_initial_ = false;
  }
  const bool stale = linked_initial_ || lighting_out_of_date();
  const uint64_t current_key = linked_initial_ ? linked_empty_key_ : bake_key_;
  if (linked_active_) {
    linked_bakes_.finish(linked_active_, !stale && !lighting_data_.empty());
    linked_active_ = 0;
  }
  if (!stale) {
    linked_key_ = linked_approval_ = 0;
    linked_bakes_ = {};
    return;
  }
  auto mode = parse_bake_timing(artist_project_.get(Scope::Project, "", "bake_timing"));
  if (!mode) return;
  linked_bakes_.set_timing(*mode);
  if (linked_key_ != current_key || !linked_revision_) {
    linked_key_ = current_key;
    linked_approval_ = 0;
    linked_settle_ = clock_now() + 0.5;
    // The queue is local to this editor scene, never transmitted as a revision126 identity.
    linked_bakes_.mark_dirty({{"local", "working", ws.token, "scene", "lighting"},
                              ++linked_revision_, BakeCost::FullScene});
  }
  const bool settling = clock_now() < linked_settle_;
  if (settling && (ui_.next_wakeup <= 0 || ui_.next_wakeup > linked_settle_))
    ui_.next_wakeup = linked_settle_;
  auto offer = linked_bakes_.next(settling);
  linked_approval_ = offer && offer->needs_approval ? offer->ticket : 0;
  if (!offer || offer->needs_approval || version_control_save_blocked()) return;
  if (!linked_scene_bake_allowed()) {
    linked_bakes_.cancel(offer->ticket);
    return;
  }
  if (!linked_bakes_.start(offer->ticket)) return;
  linked_active_ = offer->ticket;
  bake_start();
}

bool Editor::recovery_current() {
  using artist126::settings::Scope;
  if (!recovery_) return false;
  const auto &ws = livelink_workspace_;
  const auto &r = *recovery_;
  if (scene_ && artist_ready_[0] && !playing_ && !collaboration_view_only() &&
      !version_control_save_blocked() && livelink_ && livelink_->running() &&
      ws.project == project_root_ && ws.path == scene_->path && ws.generation == scene_ident_ &&
      r.generation == scene_ident_ && ws.active < ws.apps.size() &&
      livelink_->recovery_ready(r.manifest.client, scene_ident_, ws.token,
                                r.manifest.inventory.project, r.manifest.inventory.branch) &&
      r.policy == artist_project_.get(Scope::Project, "", "deletion") &&
      r.days == artist_project_.get(Scope::Project, "", "retention_days")) {
    if (r.manifest.accepts(livelink_->sessions().status(), ws.token, ws.apps[ws.active])) return true;
  }
  recovery_.reset();
  return false;
}

bool Editor::asset_sync_complete(artist126::recoverywire::Manifest manifest, uint64_t utc_now,
                                 std::optional<std::string_view> checkpoint) {
  using artist126::settings::Scope;
  recovery_.reset();
  if (!utc_now || !artist_ready_[0]) return false;
  Recovery next{std::move(manifest), {}, {}, scene_ident_,
                artist_project_.get(Scope::Project, "", "deletion"),
                artist_project_.get(Scope::Project, "", "retention_days")};
  if (checkpoint && !next.choices.load(*checkpoint)) return false;
  recovery_ = std::move(next);
  if (!recovery_current()) return false;
  recovery_->dispatch = recovery_->manifest.dispatch(
      [](const std::string &message) { Log::warn("%s", message.c_str()); });
  if (artist126::assets::queue_maintenance(recovery_->dispatch, utc_now, recovery_->days,
      [verified = recovery_->verified](const artist126::assets::Maintenance &result) {
        if (!result.recovery.admitted || !result.expiry.admitted)
          Log::warn("Asset maintenance deferred. Check sync status, retention and system time.");
        else verified->store(true);
      })) return true;
  recovery_.reset();
  return false;
}

void Editor::draw_recovery(ui::Layout &lay) {
  namespace del = artist126::deletion;
  using artist126::settings::Scope;
  auto &u = ui_;
  const auto policy = artist_project_.get(Scope::Project, "", "deletion");
  if (!livelink_workspace_.token.empty() && livelink_ && livelink_->running() && u.clipboard_set) {
    if (u.button(lay.row(), "Enable Pairing and Copy Code")) {
      const auto code = livelink_->enable_pairing();
      if (code.empty()) livelink_error_ = "Save the project scene and verify its branch before pairing.";
      else {
        u.clipboard_set(code);
        livelink_note_ = "Paste the code in the destination project and reconnect.";
        livelink_error_.clear();
      }
    }
    u.tooltip("Enable project sync for this scene until Live Link stops. Pair only trusted projects.");
  }
  if (livelink_ && active_object() && livelink_workspace_.active < livelink_workspace_.apps.size()) {
    const auto &ws = livelink_workspace_;
    for (const auto &peer : livelink_->sessions().status()) {
      if (peer.paused || peer_app(peer) != to_lower(ws.apps[ws.active]) ||
          !livelink_->sessions().allows(peer.client, peer.binding, "recovery126", 1)) continue;
      u.push_id(peer.binding.session.c_str());
      const auto label = "Restore Selected in " + peer.binding.peer;
      if (u.button(lay.row(), label.c_str())) {
        const bool sent = livelink_->restore_linked(peer.client, peer.binding.session, scene_ident_, active_object()->id);
        livelink_note_ = sent ? "Restore requested. Check the destination." : "Pair again before restoring.";
      }
      u.tooltip("Ask this paired destination to restore the selected linked object after reconnecting.");
      u.pop_id();
    }
  }
  u.label(lay.row(), "When deleted in a destination", u.theme.text_dim);
  auto choose = [&](const char *value, const char *label, const char *hint) {
    const Recti button = lay.row();
    if (u.record_buttons) u.button_rects[std::string("livelink:deletion:") + value] = button;
    if (u.button(button, label, policy == value) && policy != value &&
        !edit_artist_setting(Scope::Project, "", "deletion", value))
      Log::warn("Cannot save the deletion policy. Reopen the project and try again.");
    u.tooltip(hint);
  };
  choose("protected", "Protected Sync", "Ask whether to restore the linked copy or unlink this destination.");
  choose("two_way", "Two-way sync", "Ask before deleting the original in Blendity.");
  choose("restore", "Automatic restore", "Recreate the linked copy from Blendity.");
  const auto days = artist_project_.get(Scope::Project, "", "retention_days");
  const char *options[] = {"7 days", "14 days", "30 days", "90 days"};
  const char *values[] = {"7", "14", "30", "90"};
  int selected = -1;
  for (int i = 0; i < 4; ++i) if (days == values[i]) selected = i;
  u.label(lay.row(), "Recovery retention (days): " + days);
  if (u.combo(u.id("recovery_days"), lay.row(), selected, options, 4) && selected >= 0 &&
      !edit_artist_setting(Scope::Project, "", "retention_days", values[selected]))
    Log::warn("Cannot save Recovery retention.");
  u.tooltip("Unused generated files are permanently removed after this period. Set other durations with preferences project retention_days.");
  bool native = false;
  const auto &ws = livelink_workspace_;
  if (scene_ && artist_ready_[0] && livelink_ && livelink_->running() && !playing_ &&
      !collaboration_view_only() && !version_control_save_blocked() &&
      branch_gate_.state() == artist126::branch::State::Live && ws.active < ws.apps.size() &&
      ws.generation == scene_ident_ && ws.project == project_root_ && ws.path == scene_->path) {
    for (const auto &peer : livelink_->sessions().status()) {
      if (peer.paused || peer_app(peer) != to_lower(ws.apps[ws.active])) continue;
      const auto request = livelink_->catalog(peer.client, peer.binding.session, notice_revision_);
      if (!request.epoch) continue;
      native = true;
      u.label(lay.row(), "Native Recovery in " + peer.binding.peer + " / " + request.destination);
      if (!request.owner || policy != "two_way") continue;
      auto *object = scene_->find(request.owner);
      if (!object) continue;
      const auto id = peer.binding.session + "/" + std::to_string(request.epoch) + "/" +
                      std::to_string(request.owner) + "/" + std::to_string(request.event);
      u.push_id(id.c_str());
      u.label(lay.row(), "Remove source " + object->name + " (#" + std::to_string(request.owner) + ")?");
      const bool keep = u.button(lay.row(), "Keep Source");
      const bool eligible = !pending_change_ && !edit_mode_ && !interacting() && !collab_follow_ &&
                            selection_.size() == 1 && active_object() == object &&
                            selection_.front() == request.owner && object->children.empty();
      if (!eligible) u.label(lay.row(), "Select only this object. Parents must be handled manually.");
      const bool remove = eligible && !keep && u.button(lay.row(), "Confirm Delete Source");
      u.pop_id();
      if (!keep && !remove) continue;
      if (remove) {
        size_t matches = 0;
        scene_->for_each([&](GameObject &candidate) { matches += candidate.id == request.owner; });
        if (matches != 1) {
          livelink_note_ = "Ambiguous source identity. Repair the scene before syncing.";
          return;
        }
      }
      const auto history = livelink_->root_scope(project_root_, scene_->path, ws.token, scene_ident_);
      if (history.empty() || !livelink_->resolve(peer.client, peer.binding.session, scene_ident_, notice_revision_, request, remove)) {
        livelink_note_ = "Request changed. Reconnect and check the linked copy.";
        return;
      }
      if (remove) {
        linked_scope_ = history;
        linked_deletes_.push_back(request.owner);
        scene_->destroy(object);
        finish_object_change("Delete Linked Source", {});
        commit_undo();
      }
      return;
    }
  }
  if (!recovery_current() || !recovery_->verified->load()) {
    if (!native) u.label(lay.row(), "Waiting for verified Recovery sync", u.theme.text_dim);
    return;
  }
  if (u.button(lay.row(), "List Managed Assets")) livelink_command({"livelink", "assets"});
  u.tooltip("See the console. Use livelink assets restore <asset ID> to recover a file.");
  if (u.button(lay.row(), "Preview Folder Changes")) livelink_command({"livelink", "assets", "preview"});
  u.tooltip("Review proposed moves in the console before running livelink assets apply.");
  if (!recovery_current()) return;
  auto &r = *recovery_;
  const auto evidence = r.manifest.removal();
  if (!evidence) return;
  const auto prompt = r.choices.pending(evidence->key, evidence->source_revision);
  if (!prompt || prompt->local_event != evidence->local_event) return;
  const auto current = del::deletion_policy(r.policy);
  if (prompt->policy != current) {
    u.label(lay.row(), "Resume the previous deletion policy to resolve this request.");
    return;
  }
  const auto options_prompt = del::policy_prompt(current);
  if (!options_prompt) return;
  u.label(lay.row(), prompt->key.destination + " / " + prompt->key.scene + " / " + prompt->key.owner);
  u.label(lay.row(), options_prompt->message);
  const auto event_id = r.manifest.binding.session + "/" + prompt->key.owner + "/" +
                        std::to_string(prompt->local_event) + "/" + std::to_string(prompt->source_revision);
  u.push_id(event_id.c_str());
  for (size_t i = 0; i < options_prompt->choices.size(); ++i) {
    if (!u.button(lay.row(), options_prompt->labels[i])) continue;
    const auto fresh = r.manifest.removal();
    if (!fresh || !recovery_current() ||
        r.choices.resolve(*prompt, *fresh, current, options_prompt->choices[i], r.manifest.commit) != del::Result::applied)
      Log::warn("The removal changed or could not be saved. Recheck the linked copy.");
    break;
  }
  u.pop_id();
}

void Editor::livelink_tick() {
  if (hub::mesh_review && hub::mesh_review->reveal && scene_ &&
      std::filesystem::u8path(scene_->path).lexically_normal() ==
          std::filesystem::u8path(hub::mesh_review->file).lexically_normal()) {
    hub::mesh_review->reveal = false;
    dock_open(WindowKind::LiveLink);
  }
  bridge_job_poll();  // (task 0278)
  blend_job_poll();   // (round 374)
  if (branch_gate_.state() != artist126::branch::State::Live) return;
  if (livelink_ && livelink_->running() && scene_) poll_snapshot_inbox(false);
  if (livelink_ && scene_) livelink_->set_light_volume_bakes(&light_volume_bakes_, lv_bake_gen_);  // (round 398)
  if (!livelink_ || !scene_ || !livelink_->running()) {
    recovery_.reset();
    return;
  }
  if (save_job_) return;
  // Load Hub profiles even while Live Link waits for the first scene save.
  livelink_->texture_settings(artist_project_, texture_settings_revision_, artist_ready_[0], artist_raw_[0]);
  // A saved scene can still be showing a temporary pose or camera cut.
  const bool can_clone = !scene_dirty_ && !pending_change_ && !playing_ && !edit_mode_ &&
                         !anim_.preview && !seqr_.preview;
  if (!livelink_->use_saved_scene(project_root_, *scene_, scene_ident_, can_clone)) {
    livelink_note_ = "Waiting for a successful scene save.";
    return;
  }
  if (livelink_note_ == "Waiting for a successful scene save.") livelink_note_.clear();
  if (livelink_discovery_ && !scene_->path.empty() &&
      (livelink_workspace_.path != scene_->path || livelink_workspace_.generation != scene_ident_))
    livelink_write_discovery();
  livelink_workspace_.scope(project_root_, scene_->path, scene_ident_);
  if (history_engine_project_ == project_root_) livelink_->history_engine_cache(history_engine_path_);
  else livelink_->history_engine_cache({});
  livelink_->revision_context(fs::join(fs::parent(prefs_path_), "ll126-revisions"), project_root_,
                              scene_->path, livelink_workspace_.token, scene_ident_);
  livelink_->catalog_context(notice_revision_, artist_ready_[0] ?
      artist_project_.get(artist126::settings::Scope::Project, "", "retention_days") : "");
  livelink_->destination_policy(artist_project_.get(artist126::settings::Scope::Project, "", "deletion"));
  if (!livelink_->running()) {
    livelink_stop();
    livelink_note_ = "Scene or sync policy changed. Restart Live Link and pair again.";
    return;
  }
  bind_editor(livelink_->sessions(), this, fs::join(fs::parent(prefs_path_), "ll125-receipts"));
  using MeshEvent = artist126::mesh::Event;
  MeshEvent event = link_history_;
  link_history_ = MeshEvent::Edit;
  // Match the end-of-frame Undo boundary, including modal confirmation.
  const bool dragging = modal_.active || drag_ == Drag::Gizmo || (pending_change_ && (any_button_down() || bone_drag_.modal));
  if (event == MeshEvent::Edit && !dragging) {
    if (pending_change_) event = MeshEvent::Release;
    else if (link_drag_) event = MeshEvent::Cancel;
  }
  link_drag_ = dragging;
  using artist126::settings::Scope;
  using namespace artist126::transport;
  const auto *active = active_object();
  const auto id = active ? active->id : 0;
  const auto owner = lighting_owner(livelink_workspace_, id);
  const auto performance = artist_project_.get(Scope::Project, "", "performance");
  const auto preview = artist_project_.get(Scope::Object, owner, "preview");
  const auto profile = performance == "maximum" ? Profile::Maximum : performance == "efficient" ? Profile::Efficient :
                       performance == "custom" ? Profile::Custom : Profile::Balanced;
  const auto mode = preview == "last" ? MeshMode::LastAccurate : preview == "full" ? MeshMode::Full : MeshMode::Simplified;
  livelink_->transport_edit(id, false, profile, mode);
  livelink_->set_material_policy([this](const std::string &id) {
    return artist_project_.get(artist126::settings::Scope::Material, id, "unsupported");
  });
  livelink_->sessions().hybrid_probe = [this](uint64_t object) {
    const auto key = lighting_owner(livelink_workspace_, object);
    return (key.empty() ? artist_project_.get(Scope::Project, "", "lighting")
                        : artist_project_.get(Scope::Object, key, "lighting")) == "hybrid";
  };
  livelink_->allow_references(!edit_mode_ && !playing_ && !dragging && !pending_change_ && !collaboration_view_only() &&
                              !version_control_save_blocked() && !scene_->path.empty());
  livelink_->tick(*scene_, playing_, clock_now(),
      scene_->lighting.baked_gi && !lighting_from_unity_ ? &lighting_data_ : nullptr, scene_ident_, livelink_workspace_.token, event,
      [this](uint64_t id) { return linked_lighting_transfer(id); });
  // A tick sends at most one chunk per peer. Keep the editor waking while
  // there is work left, even with change-only redraw and the panel closed.
  if (livelink_->references_busy() || livelink_->has_pending_work() ||
      livelink_->sessions().has_pending_transfer()) {
    const auto wake = clock_now() + 0.025;
    if (!ui_.next_wakeup || wake < ui_.next_wakeup) ui_.next_wakeup = wake;
  }
  if (livelink_->take_mesh_restore()) mark_changed("Restore linked mesh");
  if (livelink_->take_reference_change()) mark_changed("Sync Engine References");
  if (!livelink_->running()) {
    livelink_stop();
    livelink_note_ = "Sync stopped. Check pairing, the saved scene and revision storage.";
    return;
  }
  if (recovery_current() && recovery_->verified->load()) {
    auto &r = *recovery_;
    if (const auto event = r.manifest.removal())
      r.choices.observe_removal(event->key, *event, artist126::deletion::deletion_policy(r.policy), r.manifest.commit);
  }
}

void Editor::livelink_status() {
  if (!livelink_ || !livelink_->running()) {
    Log::info("Live Link: off (livelink start [port]; the default port is %d)", livelink::kDefaultPort);
    return;
  }
  const livelink::Stats &s = livelink_->stats();
  const net::Server::Stats n = livelink_->net_stats();
  Log::info("Live Link: 127.0.0.1:%d, %d client(s); sent %llu messages, %.1f MB", livelink_->port(), livelink_->clients(),
            (unsigned long long)n.messages, n.bytes / 1048576.0);
  for (const std::string &c : livelink_->client_names()) Log::info("  connected: %s", c.c_str());
  Log::info("  objects %llu, transforms %llu, poses %llu, meshes %llu, deforms %llu, materials %llu, lights %llu, cameras %llu, deletes %llu",
            (unsigned long long)s.objects, (unsigned long long)s.transforms, (unsigned long long)s.poses, (unsigned long long)s.meshes,
            (unsigned long long)s.deforms, (unsigned long long)s.materials, (unsigned long long)s.lights, (unsigned long long)s.cameras,
            (unsigned long long)s.deletes);
  if (livelink_discovery_) Log::info("  discovery file: %s", livelink_discovery_path().c_str());
}

void Editor::choose_history_engine() {
  defer([this, project = project_root_] {
    if (project != project_root_ || playing_ || collaboration_view_only() || version_control_save_blocked()) return;
    std::string folder;
    const std::string title = "Choose the Unity, Godot or Unreal project for mesh backups";
    const auto result = pick_folder(title, project, folder);
    if (result == PathPick::Unavailable) picker_unavailable(title);
    if (result != PathPick::Chosen || project != project_root_) return;
    const auto path = history_engine_directory(project, folder);
    if (path.empty()) {
      livelink_note_ = "Choose an initialized engine project with a local Library, .godot or Saved folder.";
      return;
    }
    project_settings::Store settings;
    if (!settings.read(project) || (settings.get("history_storage") != "engine" &&
        (!settings.set("history_storage", "engine") || !settings.write(project)))) {
      livelink_note_ = "Could not enable engine backups. Check project settings and try again.";
      return;
    }
    load_artist_settings(false);
    history_engine_folders_[net::sha256(project)] = folder;
    history_engine_project_ = project;
    history_engine_path_ = path;
    save_prefs();
    livelink_write_discovery();
    livelink_note_ = "Mesh backups use the local cache and " + path;
  });
}

/* livelink start [port] | stop | status | install ... */
void Editor::livelink_command(const std::vector<std::string> &t) {
  const std::string verb = t.size() > 1 ? to_lower(t[1]) : "status";
  if (verb == "engine-backup" && t.size() == 2) return choose_history_engine();
  if (verb == "references") {
    bool changed = false;
    if (!scene_ || playing_ || !livelink_ || !livelink_->running() || collaboration_view_only() ||
        version_control_save_blocked() || branch_gate_.state() != artist126::branch::State::Live ||
        !livelink_->reference_command(*scene_, t, changed))
      Log::warn("Reference action refused. Check the saved scene, pairing and deletion revision.");
    else if (t.size() == 5 && t[2] == "filter") load_artist_settings(false);
    if (changed) mark_changed("Recover Engine Reference");
    return;
  }
  if (verb == "assets") {
    if (!recovery_current() || !recovery_->verified->load() ||
        !artist126::assets::queue_command(recovery_->dispatch, t, recovery_->days,
        [](const std::string &row) { Log::info("%s", row.c_str()); }))
      Log::warn("Select a connected destination with verified Recovery support.");
    return;
  }
  if (verb == "identity" && t.size() == 3 && t[2] == "enable") {
    if (!scene_ || playing_ || collaboration_view_only() || version_control_save_blocked()) return;
    livelink_workspace_.scope(project_root_, scene_->path, scene_ident_);
    if (!livelink_workspace_.enable_identity()) Log::warn("%s", livelink_workspace_.notice.c_str());
    else Log::info("Live Link persistent identity enabled.");
    return;
  }
  if ((verb == "pause" || verb == "resume") && t.size() == 3 && livelink_ && livelink_->running()) {
    auto &sessions = livelink_->sessions();
    for (const auto &peer : sessions.status()) {
      if (peer.binding.session != t[2]) continue;
      if (livelink_workspace_.transfer(sessions, peer, verb == "pause")) {
        recovery_current();
        return;
      }
    }
    Log::warn("No matching staged transfer session for %s.", verb.c_str());
    return;
  }
  if (verb == "peer") {
    if (t.size() != 3 || !livelink_workspace_.select(t[2])) {
      Log::warn("Use livelink peer unity|unreal|godot|blender");
      return;
    }
    recovery_current();
    livelink_scroll_peer_ = true;
    dock_open(WindowKind::LiveLink);
    return;
  }
  if (verb == "reload-profiles" && t.size() == 2) {
    if (!livelink_ || !livelink_->running()) {
      Log::warn("Start Live Link before reloading texture profiles.");
      return;
    }
    // Advance even on refusal so a pending copy cannot outlive its profile.
    const bool ready = livelink_->texture_settings(artist_project_, ++texture_settings_revision_,
                                                   artist_ready_[0], artist_raw_[0]);
    livelink_note_ = ready ? "Texture profiles reloaded." :
                             "Texture copies held. Check project and Hub settings, then reload profiles.";
    toast(ready ? LogLevel::Info : LogLevel::Warning, livelink_note_);
    return;
  }
  if (verb == "reconnect") {
    if (t.size() != 3 || to_lower(t[2]) != "all") {
      Log::warn("Use livelink reconnect all to interrupt all bridges.");
      return;
    }
    livelink_start(livelink_ && livelink_->running() ? livelink_requested_port_ : livelink_port_);
    return;
  }
#if __has_include("ll125/ll125_compare_ui.h")
  if (verb == "compare" && t.size() == 3 && t[2] == "cancel") {
    if (livelink_workspace_.loading) livelink_workspace_.loading->cancel = true;
    return;
  }
  if (verb == "compare" && t.size() >= 4 && t[2] == "load") {
    auto &ws = livelink_workspace_;
    ws.scope(project_root_, scene_ ? scene_->path : std::string(), scene_ident_);
    refresh_livelink_clients();
    refresh_comparison_scope();
    if (ws.loading) {
      Log::warn("A comparison is already loading.");
      return;
    }
    std::string folders = t[3];
    for (size_t i = 4; i < t.size(); ++i) folders += " " + t[i];
    auto job = std::make_shared<ll125::CaptureLoad>();
    ws.loading = job;
    ws.capture_notice = "Loading recorded display images...";
    dock_open(WindowKind::LiveLink);
    std::thread([job, folders] {
      try {
        std::array<ll125::CompareInput, 5> inputs;
        std::istringstream stream(folders);
        std::string dir;
        size_t count = 0;
        while (!job->cancel && std::getline(stream, dir, '|')) {
          dir.erase(0, dir.find_first_not_of(' '));
          dir.erase(dir.find_last_not_of(' ') + 1);
          if (++count > 4 || !ll125::load_capture_pair(dir, inputs)) {
            count = 0;
            break;
          }
        }
        if (count && !job->cancel) {
          job->prepared.prepare(std::move(inputs), &job->cancel);
          job->prepared.command("toggle");
          job->valid = true;
        }
      } catch (...) {
        job->valid = false;
      }
      job->done = true;
    }).detach();
    return;
  }
  if (verb == "compare" && t.size() == 3) {
    livelink_workspace_.scope(project_root_, scene_ ? scene_->path : std::string(), scene_ident_);
    refresh_livelink_clients();
    refresh_comparison_scope();
    if (t[2] == "report") Log::info("%s", comparison_.report().c_str());
    else comparison_.command(t[2]);
    return;
  }
#endif
  if (verb == "start") {
    livelink_start(t.size() > 2 ? std::atoi(t[2].c_str()) : livelink_port_);
    return;
  }
  if (verb == "stop") {
    livelink_stop();
    return;
  }
  if (verb == "status") {
    livelink_status();
    return;
  }
  if (verb == "install") {
    livelink_install_command(t);
    return;
  }
  Log::warn("livelink start [port] | stop | status | install blender | install unity|godot|unreal <project folder> (port 0: any free one)");
}

/* Preferences > Live Link: started with Blendity, and the port. */
void Editor::draw_livelink_settings() {
  auto &u = ui_;
  Recti r = u.popup_row(u.row_h() + u.px(4));
  u.label({r.x + u.px(12), r.y, u.px(140), r.h}, "Live Link");
  const Recti cb{r.x + u.px(160), r.y + u.px(2), r.h - u.px(4), r.h - u.px(4)};
  if (u.record_buttons) u.button_rects["pref:livelink_autostart"] = cb;
  if (u.checkbox(cb, livelink_autostart_)) save_prefs();
  u.label({cb.right() + u.px(6), r.y, u.px(170), r.h}, "Start with Blendity");
  u.tooltip("On: Live Link listens from the start and writes ~/.blendity/livelink.json, so the Blender, Unity, Godot and\n"
            "Unreal bridges connect by themselves. Off: Window > Live Link > Start.");
  u.label({r.x + u.px(360), r.y, u.px(40), r.h}, "Port", u.theme.text_dim);
  if (u.int_field(u.id("pref_ll_port"), {r.x + u.px(400), r.y + u.px(2), u.px(80), r.h - u.px(4)}, livelink_port_, 0, 65535)) save_prefs();
  u.tooltip("The first port tried (40100: the next free up to 40109 when taken; 0: any free one).");
  if (project_root_.empty()) return;
  const auto row = u.popup_row(u.row_h()+u.px(4));
  bool automatic = saved_link::include_auto(project_root_);
  const Recti box{row.x+u.px(160),row.y+u.px(2),std::max(0,row.w-u.px(168)),row.h-u.px(4)};
  if (u.record_buttons) u.button_rects["pref:livelink_autosaves"] = box;
  u.label({row.x+u.px(12),row.y,u.px(140),row.h},"Sync on save");
  if (u.toggle_row(box,"Include Autosaves",automatic)) {
    if (!saved_link::configure(project_root_,automatic)) toast(LogLevel::Warning,"Could not save Live Link preferences.");
    else if (livelink_) livelink_->include_autosaves(automatic);
  }

  u.tooltip("For this project, include automatic scene saves and saves on exit. Recovery copies stay local.");
}

void Editor::draw_livelink_window(const Recti &r) {
  auto &u = ui_;
  const int off = u.begin_scroll(u.id("livelink_panel"), r, livelink_content_h_);
  // At 1.5x the narrowest side dock needs all but the scrollbar for the project names.
  const int inset = r.w < u.px(140) ? 0 : u.px(10);
  ui::Layout lay{{r.x + inset, r.y, std::max(0, r.w - inset - u.px(10)), r.h}, r.y + u.px(8) - off};
  auto finish = [&] {
    livelink_content_h_ = lay.y + off - r.y + u.px(8);
    u.end_scroll();
  };
  lay.row_h = u.row_h();
  const bool on = livelink_ && livelink_->running();
  Recti row = lay.row();
  u.label({row.x, row.y, u.px(40), row.h}, "Port", u.theme.text_dim);
  if (u.int_field(u.id("ll_port"), {row.x + u.px(44), row.y, std::clamp(row.w - u.px(44), 0, u.px(90)), row.h}, livelink_port_, 0, 65535)) save_prefs();
  u.tooltip("The TCP port on 127.0.0.1 the bridges connect to (0: any free one). Only this computer can connect.");
  const bool wrap_start = row.w < u.px(232);
  const Recti sb = wrap_start ? lay.row() : Recti{row.x + u.px(142), row.y, u.px(90), row.h};
  if (u.record_buttons) u.button_rects["livelink:start"] = sb;
  const bool hit = artist126::ui126::draw_accessible_control(u, sb,
      {on ? "link.stop" : "link.start", on ? "Stop" : "Start", on ? "Stop listening. Bridges reconnect when you start again."
                                                      : "Listen on this computer. Blender, Unity, Godot and Unreal bridges connect automatically."});
  if (hit) {
    if (on) livelink_stop();
    else livelink_start(livelink_port_);
  }
  const Recti auto_row = wrap_start || row.w < u.px(430) ? lay.row() :
                         Recti{sb.right() + u.px(10), row.y, row.right() - sb.right() - u.px(10), row.h};
  const Recti ab{auto_row.x, auto_row.y + u.px(2), row.h - u.px(4), row.h - u.px(4)};
  if (u.record_buttons) u.button_rects["livelink:autostart"] = ab;
  if (u.checkbox(ab, livelink_autostart_)) save_prefs();
  u.tooltip("Start Live Link automatically when Blendity opens.");
  const int room = std::max(0, auto_row.right() - ab.right() - u.px(6));
  u.label({ab.right() + u.px(6), auto_row.y, room, row.h}, u.font.text_width("Start with Blendity") <= room ? "Start with Blendity" : "Auto-start", u.theme.text_dim);
  if (livelink_ && livelink_->running()) {
    const Recti reload = lay.row();
    if (u.record_buttons) u.button_rects["livelink:reload-profiles"] = reload;
    if (u.button(reload, "Reload Profiles")) livelink_command({"livelink", "reload-profiles"});
    u.tooltip("Read saved Hub texture profiles again and refresh pending copies without reconnecting.");
  }
  const std::string source = scene_ && !scene_->path.empty() ? fs::filename(scene_->path) : "Unsaved scene";
  const Recti scope = lay.row();
  u.label(scope, source + "  |  One way to local bridges", u.theme.text_bright);
  u.tooltip("Project " + project_root_ + "\nScene " + (scene_ && !scene_->path.empty() ? scene_->path : source) +
            "\nLive Link sends the current scene to connected apps on this computer. It grants no project editing access.");
  if (u.record_buttons) u.button_rects["livelink:source:" + source] = scope;
  if (!livelink_error_.empty()) u.label(lay.row(), "Couldn't start: " + livelink_error_, u.theme.accent);
  lay.space(u.px(4));
  draw_bridge_install(lay);  // (task 0278)
  if (u.button(lay.row(), "Enable engine backups...")) choose_history_engine();
  u.tooltip("Set project backup storage to Engine cache. The folder stays on this computer.");
  if (history_engine_project_ == project_root_ && !history_engine_path_.empty()) {
    u.label(lay.row(), "Engine cache: " + history_engine_path_, u.theme.text_dim);
    u.tooltip(history_engine_path_);
  }
  lay.space(u.px(4));
  draw_livelink_workspace(lay, r.y - off);
  lay.space(u.px(4));
  if (!livelink_ || !livelink_->running()) {
    if (!livelink_note_.empty()) u.label(lay.row(), livelink_note_, u.theme.accent);
    u.label(lay.row(), "Off. Start it, and the bridges (Blender, Unity, Godot, Unreal) connect by themselves.", u.theme.text_dim);
    u.label(lay.row(), "Save a scene in either editor to sync changes.", u.theme.text_dim);
    finish();
    return;
  }
  const livelink::Stats &s = livelink_->stats();
  const net::Server::Stats n = livelink_->net_stats();
  u.label(lay.row(), strprintf("Listening on 127.0.0.1:%d - %d client(s)", livelink_->port(), livelink_->clients()), u.theme.text_bright);
  if (!livelink_note_.empty()) u.label(lay.row(), livelink_note_, u.theme.text_dim);
  else u.label(lay.row(), save_job_ ? "Saving scene..." :
      scene_dirty_ || pending_change_ ? "Changes pending. Save to sync." : "Sync on save", u.theme.text_dim);
  for (const std::string &c : livelink_names_) {
    const Recti cr = lay.row();
    if (u.record_buttons) u.button_rects["livelink:client " + c] = cr;
    u.label({cr.x + u.px(12), cr.y, cr.w - u.px(12), cr.h}, "Connected: " + c);
    u.tooltip("Receiving this scene on this computer: " + c);
  }
  if (livelink_discovery_) {
    const Recti dr = lay.row();
    u.label(dr, "Bridges find it through " + livelink_discovery_path(), u.theme.text_dim);
    u.tooltip("The discovery file: the port and this scene, written while Live Link listens and removed when it stops.");
  }
  auto stat = [&](const std::string &k, const std::string &v) {
    Recti rr = lay.row();
    if (u.record_buttons) u.button_rects[k] = rr;
    u.label({rr.x, rr.y, rr.w / 2, rr.h}, k, u.theme.text_dim);
    u.label({rr.x + rr.w / 2, rr.y, rr.w / 2, rr.h}, v);
  };
  stat("Sent", strprintf("%llu messages, %.2f MB", (unsigned long long)n.messages, n.bytes / 1048576.0));
  stat("Volume peers / pending", strprintf("%llu / %llu", (unsigned long long)s.volume_peers,
                                                (unsigned long long)s.volume_pending));
  stat("Volume sets queued", strprintf("%llu (unverified)", (unsigned long long)s.volume_sets));
  u.tooltip("Live Link sends complete groups after their colliders. Pending groups wait for valid members. Bridges do not acknowledge application.");
  stat("Objects / transforms / poses", strprintf("%llu / %llu / %llu", (unsigned long long)s.objects, (unsigned long long)s.transforms, (unsigned long long)s.poses));
  stat("Meshes / deforms", strprintf("%llu / %llu (built in %.0f ms)", (unsigned long long)s.meshes, (unsigned long long)s.deforms, s.mesh_encode_ms));
  stat("Materials / lights / cameras", strprintf("%llu / %llu / %llu", (unsigned long long)s.materials, (unsigned long long)s.lights, (unsigned long long)s.cameras));
  stat("Clips", s.clips_too_big ? strprintf("%llu sent, %llu too big to send (over 32 MB baked)", (unsigned long long)s.clips, (unsigned long long)s.clips_too_big)
                                : strprintf("%llu sent", (unsigned long long)s.clips));
  stat("Replaced before sending", strprintf("%llu", (unsigned long long)n.coalesced));
  stat("Comparing the scene", strprintf("%.2f ms (most %.2f)", s.tick_ms, s.tick_ms_max));
  finish();
}

#if __has_include("ll125/ll125_compare_ui.h")
void Editor::refresh_comparison_scope() {
  auto &ws = livelink_workspace_;
  if (comparison_scene_ != scene_ident_ || comparison_project_ != project_root_ ||
      (ws.capture_notice.empty() && !ws.loading && comparison_.status(0) != "Missing")) {
    comparison_ = {};
    comparison_scene_ = scene_ident_;
    comparison_project_ = project_root_;
    ws.capture_notice.clear();
    if (ws.loading) ws.loading->cancel = true;
  }
  if (!ws.loading || !ws.loading->done) return;
  auto job = std::move(ws.loading);
  if (job->cancel) ws.capture_notice = "Comparison cancelled.";
  else if (!job->valid) ws.capture_notice = "Invalid pair, digest or shared reference. Previous views unchanged.";
  else {
    comparison_ = std::move(job->prepared);
    ws.capture_notice = "Recorded display images only. Current scene, depth and HDR not verified.";
  }
}
#endif

net::Server::Stats Editor::refresh_livelink_clients() {
  const bool running = livelink_ && livelink_->running();
  auto clients = running ? livelink_->client_names() : std::vector<std::string>{};
  const auto stats = running ? livelink_->net_stats() : net::Server::Stats{};
  if (livelink_connections_ != stats.accepted || clients != livelink_names_) {
    livelink_connections_ = stats.accepted;
    livelink_names_.swap(clients);
    clear_livelink_session_ui();
  }
  return stats;
}

void Editor::draw_livelink_workspace(ui::Layout &lay, int scroll_origin) {
  auto &u = ui_;
  auto &workspace = livelink_workspace_;
  workspace.scope(project_root_, scene_ ? scene_->path : std::string(), scene_ident_);
  const bool running = livelink_ && livelink_->running();
  const auto stats = refresh_livelink_clients();
  livelink_panel_drawn_ = true;
  const auto cards = workspace.cards(livelink_names_, stats.queued_bytes, livelink_error_);
  auto text = [&](const std::string &s) {
    for (const auto &line : u.wrap_lines(s, std::max(1, lay.area.w - u.px(6))))
      u.label(lay.row(), s.substr(line.first, line.second - line.first));
  };
  if (running) {
    if (auto prompt = livelink_->texture_prompt()) {
      u.push_id(("texture-loss-" + std::to_string(prompt->id)).c_str());
      text(prompt->warning);
      if (u.button(lay.row(), "Send This Copy")) livelink_->texture_answer(prompt->id, true);
      if (u.button(lay.row(), "Keep Previous Texture")) livelink_->texture_answer(prompt->id, false);
      u.pop_id();
    }
    if (hub::mesh_review && scene_ && !livelink_->restoring_mesh()) {
      const auto &review = *hub::mesh_review;
      const auto &entry = review.entry;
      const auto mode = review.choice;
      text("Selected mesh revision " + std::to_string(entry.change.revision) + " / " +
           std::to_string(entry.bytes) + " bytes / " + entry.change.stream);
      const std::string engine = livelink_names_.size() == 1 ? livelink_names_.front() : "the paired engine";
      text("Destination: " + review.file + " / " + engine);
      text(mode == RestoreChoice::Both ? "Restore in Blendity and " + engine + " and resume sync" :
           mode == RestoreChoice::Review ? "Restore in " + engine + " and pause sync for review" :
                                           "Restore in " + engine + " until the next geometry edit");
      const auto path = [](const std::string &s) { return std::filesystem::u8path(s).lexically_normal(); };
      auto *object = active_object();
      if (path(scene_->path) != path(review.file) || path(project_root_) != path(review.project) ||
          path(review.cache) != path(history_session::cache(fs::parent(prefs_path_), project_root_)))
        text("Reopen the selected project and scene to restore this version.");
      else if (!object || history_session::stream(livelink_->instance_scope(), object->id) != entry.change.stream)
        text("Pair the original engine scene and select the source mesh.");
      else if (!playing_ && !edit_mode_ && !pending_change_ && !modal_.active && !collaboration_view_only() &&
               !version_control_save_blocked() && u.button(lay.row(), "Confirm Restore for " + object->name)) {
        livelink_->review_mesh(*scene_, object->id, entry, mode, review.scene_digest);
      }
      if (u.button(lay.row(), "Discard Mesh Restore Request")) {
        if (mode == RestoreChoice::Both)
          history_session::retire(history_session::recovery_cache(review.cache, review.file), entry.change);
        hub::mesh_review.reset();
      }
    }
    if (!livelink_->restore_status().empty()) text(livelink_->restore_status());
    if (livelink_->reviewing_mesh() && u.button(lay.row(), "Resume Mesh Sync")) livelink_->resume_mesh();
    if (auto prompt = livelink_->history_prompt()) {
      text(prompt->warning);
      if (u.button(lay.row(), "Retry Mesh Backup")) livelink_->history_answer(*prompt, BackupChoice::Retry);
      if (u.button(lay.row(), "Skip This Mesh Update")) livelink_->history_answer(*prompt, BackupChoice::Skip);
      if (u.button(lay.row(), "Replace Without Backup")) livelink_->history_answer(*prompt, BackupChoice::Overwrite);
    }
    text(strprintf("All bridges: %zu B queued, %llu dropped connections", stats.queued_bytes,
                   (unsigned long long)stats.dropped));
    const auto &transfer = livelink_->stats();
    if (!transfer.texture_description.empty()) text(transfer.texture_description);
    if (transfer.texture_file)
      text(strprintf("Last texture copy %llu B, queued frames %llu B, estimated GPU %llu B (RGBA8 or RGBA32F with mips)",
                     (unsigned long long)transfer.texture_file, (unsigned long long)transfer.texture_frames,
                     (unsigned long long)transfer.texture_gpu));
    const Recti restart = lay.row();
    if (u.record_buttons) u.button_rects["livelink:reconnect"] = restart;
    if (u.button(restart, u.font.text_width("Reconnect All") + u.px(12) <= restart.w ? "Reconnect All" : "Retry All")) {
      livelink_command({"livelink", "reconnect", "all"});
      return;
    }
    u.tooltip("Restart the listener using the same port setting. All transfers are interrupted. Bridges must connect again.");
  }
  for (size_t i = 0; i < cards.size(); ++i) {
    const auto &card = cards[i];
    lay.space(u.px(4));
    const Recti button = lay.row();
    if (u.record_buttons) {
      u.button_rects["livelink:peer:" + to_lower(card.app)] = button;
      if (workspace.active == i) u.button_rects["livelink:selected:" + to_lower(card.app)] = button;
    }
    if (u.button(button, card.app, workspace.active == i)) {
      if (workspace.active != i) recovery_.reset();
      workspace.select(card.app);
    }
    u.tooltip("Inspect " + card.app + " without changing any transfers.");
    if (workspace.active == i && livelink_scroll_peer_) {
      u.scroll_to(u.id("livelink_panel"), button.y - scroll_origin);
      livelink_scroll_peer_ = false;
    }
    const std::string prefix = workspace.active == i ? "Selected - " : "";
    text(prefix + (card.clients.empty() ? "Offline" : "Connected"));
    if (card.clients.empty() && workspace.active == i)
      text(running ? "Open the bridge in " + card.app + " or reconnect all." : "Start Live Link to connect.");
    for (const auto &name : card.clients) text(name);
    if (!card.pending.empty()) text("Legacy: " + card.pending);
    if (!card.error.empty()) text(card.clients.empty() ? card.error : "Legacy: " + card.error);
  }
  lay.space(u.px(6));
  const bool writable = scene_ && !playing_ && !collaboration_view_only();
  const bool stale = scene_ && !lighting_data_.empty() && lighting_out_of_date();
  const bool current = scene_ && scene_->lighting.baked_gi && !lighting_from_unity_ && !baking_ &&
                       !lighting_data_.empty() && !stale;
  if (workspace.token.empty()) {
    text("Temporary scene. Enable Identity to store an ID beside this saved scene for future sessions.");
    if (writable) {
      if (u.button(lay.row(), "Enable Identity") && !version_control_save_blocked() && workspace.enable_identity()) livelink_write_discovery();
      u.tooltip("Save the scene inside this project first. Create a persistent ID beside it so bridges can recognize it after reconnecting.");
    }
  } else text("Persistent scene identity");
  if (running && scene_) {
    if (!livelink_names_.empty() && !livelink_->receiving_references())
      text("One-way connection. Save both scenes and check Project pairing in Unity.");
    auto &sessions = livelink_->sessions();
    show_sessions(sessions, sessions.status(), workspace, u, lay, writable, *scene_, active_object(), lighting_data_, current && artist_ready_[0], artist_project_,
                  artist_raw_[0], [this] { return !version_control_save_blocked(); });
  }
  const auto *instance = active_object();
  const auto placement_id = instance ? link_update::placement(*instance) : 0;
  if (running && writable && artist_ready_[0] && !version_control_save_blocked() &&
      branch_gate_.state() == artist126::branch::State::Live && !workspace.token.empty() &&
      selection_.size() == 1 && instance && placement_id && instance->mesh_filter() &&
      instance->mesh_filter()->mesh && workspace.token == livelink_->instance_scope().scene) {
    const auto &scope = livelink_->instance_scope();
    const link_identity::Target target{scope, std::to_string(placement_id), "mesh",
                                       link_update::source(placement_id)};
    const auto mode = link_instances::requested(artist_project_, scope, target);
    const auto keys = link_identity::keys(scope, target);
    if (keys && mode) {
      text("Selected copy: " + instance->name + " / requested mode: " + link_instances::name(*mode));
      const char *counts[] = {"Adaptive", "1", "5", "10", "25"};
      const auto saved = artist_project_.get(artist126::settings::Scope::Object, keys->level_mesh, "history_count");
      int selected = 0;
      for (int i = 1; i < 5; ++i) if (saved == counts[i]) selected = i;
      text("Backups for this mesh source");
      if (u.combo(u.id("mesh backup count"), lay.row(), selected, counts, 5) &&
          selected >= 0 && selected < 5 &&
          !edit_artist_setting(artist126::settings::Scope::Object, keys->level_mesh, "history_count",
                               selected ? counts[selected] : "auto", !selected))
        livelink_note_ = "Could not save the mesh backup count.";
      if (const auto next = instance_controls(u, lay, keys->placement, *mode)) {
        size_t matches = 0;
        scene_->for_each([&](GameObject &object) { matches += link_update::placement(object) == placement_id; });
        if (matches != 1 || livelink_->root_scope(project_root_, scene_->path, workspace.token, scene_ident_).empty())
          livelink_note_ = "Check scene and copy identities before changing the link.";
        else if (!edit_artist_setting(artist126::settings::Scope::Object, keys->placement, "instance_mode",
                                      link_instances::name(*next), *next == link_instances::Mode::Follow))
          livelink_note_ = "Could not save the copy setting. Reopen the project and retry.";
        else livelink_note_ = "Copy setting saved. Check each destination after sync.";
      }
    }
  }
  if (running && writable && !pending_change_ && !version_control_save_blocked() &&
      branch_gate_.state() == artist126::branch::State::Live) {
    bool saved = false;
    if (livelink_->draw_references(u, lay, *scene_, saved)) mark_changed("Recover Engine Reference");
    if (saved) load_artist_settings(false);
  }
  if (writable && artist_ready_[0] && !version_control_save_blocked()) draw_recovery(lay);
  if (writable && artist_ready_[0]) {
    using artist126::settings::Scope;
    auto choice = [&](Scope scope, const std::string &owner, const char *key, const char *label,
                      const char *const *names, const char *const *values) {
      const auto value = artist_project_.get(scope, owner, key);
      int selected = value == values[2] ? 2 : value == values[1] ? 1 : 0;
      text(label);
      u.push_id(label);
      if (u.combo(u.id("policy"), lay.row(), selected, names, 3) &&
          !edit_artist_setting(scope, owner, key, values[selected]))
        workspace.notice = "Could not save lighting settings. Reopen the project and retry.";
      u.pop_id();
    };
    const char *names[] = {"Hybrid", "Blendity", "Engine"};
    const char *values[] = {"hybrid", "blendity", "engine"};
    choice(Scope::Project, "", "lighting", "Project lighting", names, values);
    auto *selected = active_object();
    const auto owner = lighting_owner(workspace, selected ? selected->id : 0);
    if (!owner.empty()) {
      const char *options[] = {"Use Project Lighting", "Hybrid", "Blendity", "Engine"};
      const auto value = artist_project_.get(Scope::Object, owner, "lighting");
      int index = artist_project_.has_override(Scope::Object, owner, "lighting")
          ? (value == "engine" ? 3 : value == "blendity" ? 2 : 1) : 0;
      text("Active object lighting");
      u.push_id(owner.c_str());
      if (u.combo(u.id("object-lighting"), lay.row(), index, options, 4) &&
          !edit_artist_setting(Scope::Object, owner, "lighting", index ? values[index - 1] : "", !index))
        workspace.notice = "Could not save the lighting override.";
      u.pop_id();
    }
    const char *timings[] = {"Smart Automatic", "Fully Automatic", "Manual"};
    const char *keys[] = {"smart", "automatic", "manual"};
    choice(Scope::Project, "", "bake_timing", "Bake timing", timings, keys);
  }
  if (!workspace.notice.empty()) text(workspace.notice);
  if (!bake_status_.empty()) text(bake_status_);
  if (baking_) {
    if (u.button(lay.row(), "Cancel Bake")) bake_cancel();
    u.tooltip("Request cancellation of the running Blendity lighting bake.");
  } else if (writable && scene_->lighting.baked_gi && !lighting_from_unity_) {
    if ((stale || linked_initial_) && linked_approval_) {
      text("Lighting changed. Bake the whole scene and replace the previous bake?");
      if (u.button(lay.row(), "Bake Changes") && !version_control_save_blocked() &&
          !interacting() && linked_key_ == lightmap_scene_key() && linked_scene_bake_allowed() &&
          linked_bakes_.start(linked_approval_, true)) {
        linked_active_ = linked_approval_;
        linked_approval_ = 0;
        bake_start();
      }
      if (u.button(lay.row(), "Keep Previous Bake")) {
        linked_bakes_.cancel(linked_approval_);
        linked_approval_ = 0;
      }
    } else if (!workspace.confirm_bake) {
      if (u.button(lay.row(), (stale || linked_initial_) ? "Bake Changes" : "Bake Scene...")) workspace.confirm_bake = true;
      u.tooltip("Review the whole-scene lighting bake. Nothing changes until you choose Start Bake.");
    } else {
      text("Generate lighting for the entire Blendity scene and replace the local bake?");
      if (u.button(lay.row(), "Start Bake")) {
        workspace.confirm_bake = false;
        if (!version_control_save_blocked() && linked_scene_bake_allowed()) bake_start();
      }
      u.tooltip("Bake lighting for the entire Blendity scene and replace the local bake.");
      if (u.button(lay.row(), "Keep Current")) workspace.confirm_bake = false;
      u.tooltip("Dismiss the confirmation and keep the current lighting.");
    }
  } else {
    workspace.confirm_bake = false;
    if (lighting_from_unity_) text("Imported Unity lighting protected.");
  }
#if __has_include("ll125/ll125_bake_ui.h")
  // Page transfers are whole-scene operations. Inspect individual owner bindings separately.
  std::vector<ll125::BakeUiRoom> rooms;
  // Keep rendering bounded even when an entire level is selected.
  const bool large = selection_.size() > 16;
  if (large) text("Bake details show the active object. Select up to 16 objects to inspect them together.");
  const auto add_room = [&](uint64_t id) {
    const auto *object = scene_ ? scene_->find(id) : nullptr;
    if (!object) return;
    auto &room = rooms.emplace_back();
    room.owner = std::to_string(id);
    room.scope = project_root_ + "/" + std::to_string(scene_ident_) + "/" + cards[workspace.active].app + "/" + room.owner;
    room.name = object->name;
    room.source = lighting_from_unity_ ? "Unity" : "Blendity";
    room.request.origin_echo = room.request.protected_bake = lighting_from_unity_;
    const auto found = lighting_data_.entries.find(id);
    if (found != lighting_data_.entries.end() && found->second.page >= 0 &&
        size_t(found->second.page) < lighting_data_.pages.size()) {
      const auto &page = lighting_data_.pages[found->second.page];
      room.request.width = page.width;
      room.request.height = page.height;
      room.request.uv2 = !found->second.tri_uv.empty();
      room.request.current = current && room.request.uv2;
    }
    if (stale) room.stale = "Scene changed since the last bake";
    room.skip = "Use the scene controls for whole-atlas operations";
  };
  if (large) add_room(active_);
  else for (uint64_t id : selection_) add_room(id);
  const auto action = ll125::draw_bake_ui(u, lay, livelink_bake_ui_, rooms);
  if (action.kind == ll125::BakeUiKind::Reveal) {
    for (const auto &room : rooms) {
      if (room.owner != action.owner || room.scope != action.scope) continue;
      select(std::strtoull(room.owner.c_str(), nullptr, 10));
      frame_selected();
      break;
    }
  }
#endif
#if __has_include("ll125/ll125_review_ui.h")
  ll125::set_review_provider([](Editor &editor) -> ll125::ReviewProject * {
    if (!editor.livelink_ || !editor.livelink_->running() || editor.livelink_workspace_.token.empty()) return nullptr;
    auto *project = review_for(editor.livelink_->sessions());
    return project && project->project() == editor.livelink_workspace_.token ? project : nullptr;
  });
  ll125::draw_review(*this, u, lay, playing_ || !writable);
#endif
#if __has_include("ll125/ll125_compare_ui.h")
  refresh_comparison_scope();
  if (!workspace.capture_notice.empty()) text(workspace.capture_notice);
  if (workspace.loading && u.button(lay.row(), "Cancel Load")) workspace.loading->cancel = true;
  text("Console: livelink compare load <pair folder> | <next folder>");
  ll125::draw_compare_ui(u, lay, comparison_);
#endif
}

}  // namespace bl
