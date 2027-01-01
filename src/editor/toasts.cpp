// SPDX-License-Identifier: GPL-2.0-or-later
// Toasts (task 0252, ADR 0085 F1): every new warning or error of the log shown over the Scene view for three seconds,
// the newest on top, three at most; a refusal that knows its remedy carries a Fix button that runs a console command
// (Nielsen H9: help the user recognise, diagnose and recover). The log line stays, so the Console and the tests reading
// the log see nothing new. The HCI study's instrument writes the same events to a file when BLENDITY_HCI_LOG names one.
#include "editor.h"
#include "blockout_snap.h"
#include "editor_collaboration.h"

#include "../core/core.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <fstream>
#include <string_view>

namespace bl {

// ADR 0193. Never reconstruct a command from a log line. Only these literals can
// reach the dispatcher. The history itself retains no argument supplied by a user.
namespace {
struct Remedy { const char *command, *title; };
constexpr Remedy remedies[] = {
    {"stop", "Stop Play"}, {"play", "Stop Play"}, {"set Lighting.RealtimeGI true", "Turn Realtime GI on"},
    {"lighting markstatic", "Mark static meshes"}, {"surface new", "Create a surface"}, {"surface maps", "Load mesh maps"},
    {"paint on", "Enter Paint Mode"}, {"uv unwrap", "Unwrap the mesh"}, {"applymods", "Apply modifiers"},
    {"blockout bake", "Bake to mesh"}, {"bakedialog maps", "Open Bake Mesh Maps"},
    {"window Animation", "Open Animation"}, {"window Textures", "Open Textures"}, {"window Rigging", "Open Rigging"},
    {"window Lighting", "Open Lighting"}, {"window Project", "Open Project"}, {"window Render", "Open Render"},
    {"window Modeling Tools", "Open Modeling Tools"}, {"preferences", "Open Preferences"},
    {"anim record on", "Turn Record on"}, {"autopose on", "Turn AutoPosing on"}, {"pose copy", "Copy pose"},
    {"assist on physics", "Enable physics tools"}, {"assist on walk", "Enable Walk Cycle"},
    {"assist on footsteps", "Enable Footsteps"}, {"assist on locomotion", "Enable Locomotion"},
    {"assist on ai", "Enable AI Inbetweening"}, {"ai install", "Install AI Inbetweening"},
    {"update libs", "Get Blender's libraries"}, {"update libson", "Use Blender's libraries"},
    {"unity lightmaps", "Use Unity's lightmaps"},
    {"meshmaps cancel", "Cancel Mesh Maps"}, {"sculpt remesh cancel", "Cancel Quad Remesh"},
    {"jobs cancel Bake Textures", "Cancel Bake Textures"}, {"ai finetune stop", "Stop fitting"},
    {"jobs cancel mesh", "Cancel mesh operation"}};
}  // namespace

Editor::NoticeRef Editor::notice_context(GameObject *g) const {
  NoticeRef r;
  r.project = std::hash<std::string>{}(project_root_);
  r.scene = scene_ ? scene_->serial : 0;
  r.revision = notice_revision_;
  r.playing = playing_;
  r.edit = edit_mode_;
  r.structure = edit_epoch::structure();
  r.writable = !collaboration_view_only() && !version_control_mutating();
  if (collab_follow_) {
    if (!collab_base_ || collab_bound_scene_ != scene_.get()) r.writable = false;
    else {
      const auto network = collaboration_->network_view();
      r.writable &= network.project == collab_base_->project && !network.restricted_copy &&
                    (!network.authority_enrolled || network.authority_host);
      r.project ^= std::hash<std::string>{}(collab_base_->project);
    }
  }
  auto mix = [&](uint64_t value) { r.selection = (r.selection ^ value) * 1099511628211ull; };
  // Apply Modifiers and Bake to Mesh may operate on more than the active object.
  for (auto id : selection_) {
    mix(id);
    const GameObject *other = !playing_ && scene_ ? scene_->find(id) : nullptr;
    if (!other || other == g) continue;
    mix(other->transform_version);
    if (const auto *filter = other->mesh_filter(); filter && filter->mesh) {
      mix(filter->mesh->uid.v);
      mix(filter->mesh->version);
      mix(filter->mesh->deform_version);
    }
  }
  if (g) {
    r.target = g->id;
    r.pose = g->transform_version;
    const auto *mf = g->mesh_filter();
    if (mf && mf->mesh) {
      r.mesh = mf->mesh->uid.v;
      r.version = mf->mesh->version;
      r.deform = mf->mesh->deform_version;
    }
  }
  return r;
}

uint64_t Editor::remember_notice(NoticeRef ref, NoticeEnd end, const char *title, const char *action) {
  if (notices_.size() >= 64) notices_.erase(notices_.begin());
  notices_.push_back({++notice_serial_, ref, end, title, action});
  return notice_serial_;
}

// Job labels can recur between two frames. Give each actual worker its own
// identity, independent of its address and of the tray's phase labels.
uint64_t Editor::notice_job(const std::string &cmd, bool capture) {
  auto token = [this, capture](auto &job) -> uint64_t {
    if (!job || job->done.load() || job->cancel.load()) return 0;
    if (capture && !job->notice_id) job->notice_id = ++notice_serial_;
    return job->notice_id;
  };
  if (cmd == "meshmaps cancel") return token(meshmaps_job_);
  if (cmd == "jobs cancel Bake Textures") return token(texbake_job_);
  if (cmd == "jobs cancel mesh") return token(mesh_job_);
  if (cmd == "sculpt remesh cancel") return token(sculpt_remesh_);
  if (cmd == "ai finetune stop") return token(ai_.tune);
  return 0;
}

uint64_t Editor::remember_action(const std::string &cmd) {
  if (cmd.empty()) return 0;
  const bool mesh_cancel = mesh_job_ && cmd == "jobs cancel " + mesh_job_->label;
  for (const Remedy &r : remedies) {
    if (cmd != r.command && !(mesh_cancel && std::string_view(r.command) == "jobs cancel mesh")) continue;
    NoticeRef ref = notice_context(active_object());
    ref.job = notice_job(r.command, true);
    if ((cmd.find("cancel") != std::string::npos || cmd == "ai finetune stop") && !ref.job) return 0;
    return remember_notice(ref, NoticeEnd::Action, r.title, r.command);
  }
  return 0;
}

Editor::Notice *Editor::notice_find(uint64_t id) {
  if (id)
    for (auto &n : notices_)
      if (n.id == id) return &n;
  return nullptr;
}

bool Editor::notice_ready(const Notice &n) {
  if (!n.command || !scene_) return false;
  const auto &r = n.ref;
  GameObject *g = active_object();
  const auto now = notice_context(g);
  if (!r.scene || r.project != now.project || r.scene != now.scene || !r.writable || !now.writable ||
      r.playing != now.playing || r.edit != now.edit || r.target != now.target || r.selection != now.selection ||
      (r.target && scene_->find(r.target) != g)) return false;
  const std::string_view cmd(n.command);
  // Play updates the pose every frame. Stop targets the Play session, not the moving mesh.
  if (cmd == "stop" || cmd == "play") return playing_;
  if (r.revision != now.revision || r.mesh != now.mesh || r.version != now.version || r.pose != now.pose ||
      r.deform != now.deform) return false;
  if (r.job) return notice_job(n.command) == r.job;
  if (r.target && !r.mesh && r.structure != now.structure) return false;
  if (cmd == "set Lighting.RealtimeGI true") return !scene_->lighting.realtime_gi;
  if (cmd == "blockout bake") return g && (g->get<Blockout>() || g->get<BlockoutPiece>());
  if (cmd == "surface new") return g && r.mesh && !surface_of(g, nullptr);
  if (cmd == "uv unwrap") return g && r.mesh && unwrap_availability().enabled();
  if (cmd == "applymods" || cmd == "surface maps" || cmd == "bakedialog maps") return g && r.mesh;
  return true;
}

void Editor::notice_request(uint64_t id) {
  defer([this, id] {
    auto *n = notice_find(id);
    if (!n || !notice_ready(*n)) {
      if (n) n->command = nullptr;
      Log::warn("This action expired. Check the current selection and try from the original control.");
      return;
    }
    std::string cmd = n->command;
    n->command = nullptr;  // Consume before calling an owner that may itself post notices.
    if (cmd == "jobs cancel mesh") cmd = "jobs cancel " + mesh_job_->label;
    hci_log("fix\t" + cmd);
    command(cmd);
  });
}

void Editor::toast(LogLevel level, const std::string &text, const std::string &fix_cmd, const std::string &fix_label, uint64_t notice) {
  if (!notice) notice = remember_action(fix_cmd);
  for (Toast &t : toasts_)
    if (t.text == text) {  // (the same message again: one toast, a count)
      t.count++, t.born = clock_now();
      t.notice = notice, t.fix_cmd = notice ? fix_cmd : "", t.fix_label = notice ? fix_label : "";
      return;
    }
  if (level == LogLevel::Info && toasts_.size() >= 3) {  // (an Info toast never pushes out a warning or an error: the oldest Info goes, or none)
    const auto victim = std::find_if(toasts_.rbegin(), toasts_.rend(), [](const Toast &o) { return o.level == LogLevel::Info; });
    if (victim == toasts_.rend()) return;
    toasts_.erase(std::next(victim).base());
  }
  Toast t;
  t.text = text, t.notice = notice, t.fix_cmd = notice ? fix_cmd : "", t.fix_label = notice ? fix_label : "", t.level = level, t.born = clock_now();
  toasts_.insert(toasts_.begin(), t);
  while (toasts_.size() > 3) toasts_.pop_back();
  hci_log("toast\t" + text + (t.fix_cmd.empty() ? "" : "\tfix: " + t.fix_cmd));
  ui_.redraw = true;
}

/* A refusal that knows its remedy: the warning is logged as before, and the toast it becomes gets the Fix button. */
void Editor::refuse(const std::string &text, const std::string &fix_cmd, const std::string &fix_label) {
  const uint64_t notice = remember_action(fix_cmd);
  const auto line = Log::add(LogLevel::Warning, text);
  refuse_pending_.push_back({line, fix_cmd, fix_label, notice});
}

/* Each frame after the log is fetched: the new warnings and errors become toasts; the timers run; old toasts leave. */
void Editor::toasts_poll() {
  if (!toast_started_) {  // (the log the editor opened with - earlier tests' and sessions' lines - is history, not news)
    toast_started_ = true, toast_seen_ = log_.size();
    refuse_pending_.clear();
    return;
  }
  for (size_t i = std::min(toast_seen_, log_.size()); i < log_.size(); i++) {
    const LogEntry &e = log_[i];
    if (e.level == LogLevel::Info) continue;
    // Equal messages collapse into one toast. Another editor can repeat the warning
    // in the same poll. Keep this editor's most recent matching Fix for that batch.
    const auto fix = std::find_if(refuse_pending_.rbegin(), refuse_pending_.rend(), [&](const PendingFix &f) {
      return e.level == LogLevel::Warning && f.line.generation == log_gen_ && f.line.index >= log_seen_ &&
             f.line.index - log_seen_ <= i && log_[f.line.index - log_seen_].text == e.text;
    });
    if (fix == refuse_pending_.rend()) toast(e.level, e.text);
    else toast(e.level, e.text, fix->notice ? fix->cmd : "", fix->label, fix->notice);
  }
  refuse_pending_.clear();  // (a refusal whose line was filtered or cleared keeps no fix for a later line)
  toast_seen_ = log_.size();
  const double now = clock_now();
  if (toasts_.empty()) return;
  const size_t before = toasts_.size();
  toasts_.erase(std::remove_if(toasts_.begin(), toasts_.end(), [now](const Toast &t) { return now - t.born > 3.0; }), toasts_.end());
  if (toasts_.size() != before) ui_.redraw = true;
  if (!toasts_.empty()) ui_.redraw = true;  // (the timers draw)
}

/* The clicks on the toasts, taken before the Scene view's own handling: the text opens the Console, the Fix button runs
 * its command (deferred a frame, as a palette command is). The rectangles are the last draw's. */
bool Editor::toasts_update(const Recti &view) {
  if (toasts_.empty() || toast_rects_.empty()) return false;
  auto &u = ui_;
  // Adjust Last paints after the notices. Its actual bounds win on the frame it changes size.
  if (scene_drawn_ && !last_op_hidden_ &&
      (u.hovered(obj_last_rect_) || u.hovered(last_op_rect_))) return false;
  bool over = false;
  for (const ToastRects &tr : toast_rects_) {
    if (!u.hovered(tr.frame.intersect(view))) continue;
    // A plain warning can sit over the next corner or remain after restarting
    // the Room tool. Keep it visible without taking the click or pausing expiry.
    if (room_.active && !toasts_on_dock_ && !tr.notice) continue;
    over = true;
    const auto it = std::find_if(toasts_.begin(), toasts_.end(), [&](const Toast &t) { return t.text == tr.key; });
    if (it != toasts_.end()) it->born = clock_now() - 0.5;  // (the timer waits while the pointer is on it: 2.5 s left once it leaves)
    if (!u.in.pressed[0]) continue;
    u.consume_click();
    if (tr.notice && u.hovered(tr.fix)) {
      if (it == toasts_.end() || it->notice != tr.notice) return true;
      notice_request(tr.notice);
      if (it != toasts_.end()) toasts_.erase(it);
      toast_rects_.clear();
      return true;
    }
    console_actions_ = false;  // A click on the message requests the original log entry.
    dock_open(WindowKind::Console);
    return true;
  }
  return over;
}

void Editor::draw_toasts(const Recti &view) {
  toast_rects_.clear();
  if (toasts_.empty()) return;
  auto &u = ui_;
  const int lh = u.font.line_height(), pad = u.px(8), gap = u.px(6);
  const int min_h = std::max(lh + 2 * pad, tablet_ ? u.px(34) : 0);
  const int chrome = 2 * pad + lh;
  Recti area = view.shrink(u.px(10));
  int bottom = area.bottom();
  if (scene_drawn_) {
    // These controls draw later and need their full hit areas even on the first frame.
    const bool panel = !last_op_hidden_ && obj_last_valid();
    if (room_.active || (!playing_ && !edit_mode_ && scene_ && blockout_snap::selected(*scene_, selection_))) {
      const Recti bar = blockout_snap::placement_bar(u, view, panel);
      if (!bar.empty()) bottom = std::min(bottom, bar.y - gap);
    }
    if (panel || (!last_op_hidden_ && edit_mode_ && last_op_valid())) {
      // Prefer the full width above the last measured panel. Until it has drawn,
      // or while it expands, use the strip beside it to avoid covering its controls.
      const Recti measured = panel ? obj_last_rect_ : last_op_rect_;
      const bool open = panel ? obj_last_open_ : last_op_open_;
      const int reserve = blockout_snap::adjust_panel_width(u, view) + gap;
      const int top = scene_drawn_ && !piloted_camera() ? view_gizmo_rect(view).bottom() + gap : area.y;
      const bool beside = area.w - reserve >= chrome + lh;
      if (!measured.empty() && measured.intersect(view) == measured &&
          (!open || measured.h > u.row_h() + u.px(6)) &&
          (!beside || measured.y - gap - top >= min_h + lh)) {
        bottom = std::min(bottom, measured.y - gap);
      }
      else {
        area.x += reserve;
        area.w -= reserve;
      }
    }
  }
  if (scene_drawn_ && !piloted_camera()) {
    // draw_scene_view paints the statistics and gizmo over the toasts. Reserve
    // the tallest statistics block, including the extra Edit Mode row.
    const int rows = (edit_mode_ ? 6 : 5) + (shading_ == Shading::Shaded ? 1 : 0);
    if (show_stats_) area.y = view.y + u.px(8) + rows * lh + gap;
    const Recti gizmo = view_gizmo_rect(view);
    const int below = std::max(area.y, gizmo.bottom() + gap);
    const int left_width = gizmo.x - gap - area.x;
    if (bottom - below >= min_h + lh || left_width < chrome + lh) area.y = below;
    else area.w = left_width;  // A shallow view still has room beside the gizmo.
  }
  area.h = bottom - area.y;
  // Measure the whole stack before placing it. A wrapped warning can take
  // several rows, and clipping it early would hide its remedy.
  struct NoticeLayout {
    std::string text;
    std::vector<std::pair<size_t, size_t>> lines;
    int width = 0, height = 0, button_width = 0;
    size_t shown = 0;
  };
  std::array<NoticeLayout, 3> layouts;
  size_t visible = 0;
  int y = area.y;
  for (Toast &t : toasts_) {
    const int available = area.bottom() - y;
    if (available < min_h || area.w < chrome + lh || visible == layouts.size()) break;
    auto &layout = layouts[visible++];
    auto &text = layout.text;
    // Limit per-frame measurement and wrapping of long diagnostics. Keep the full log key.
    size_t end_byte = std::min<size_t>(t.text.size(), 2048);
    while (end_byte && end_byte < t.text.size() && (t.text[end_byte] & 0xc0) == 0x80) --end_byte;
    text = t.text.substr(0, end_byte);
    if (end_byte < t.text.size()) text += "...";
    else if (t.count > 1) text += strprintf("  x%d", t.count);
    auto *action = notice_find(t.notice);
    if (action && !notice_ready(*action)) action->command = nullptr;
    int bw = !action || !action->command ? 0 : u.font.text_width("Fix: " + t.fix_label) + u.px(28);
    if (bw) {
      // Keep a usable Fix target even when the full caption only fits in its tooltip.
      bw = std::min(bw, area.w - chrome - gap - lh);
      if (bw < u.font.text_width("Fix") + 2 * pad) bw = 0;
    }
    const int extra = chrome + (bw ? bw + gap : 0);
    layout.button_width = bw;
    layout.width = std::min(area.w, u.font.text_width(text) + extra);
    layout.lines = u.wrap_lines(text, layout.width - extra);
    layout.shown = std::min(layout.lines.size(), size_t((available - 2 * pad) / lh));
    layout.height = std::max(min_h, int(layout.shown) * lh + 2 * pad);
    y += layout.height + gap;
  }
  // Keep the center free for picking and the Move handle. In a shallow
  // view, use the full space reserved above so the warning stays readable.
  const int lower = view.y + view.h / 2 + u.px(64);
  const int stack_height = y - area.y - gap;
  y = area.y;
  if (scene_drawn_) y = std::max(area.y, std::min(lower, bottom - stack_height));
  for (size_t i = 0; i < visible; i++) {
    Toast &t = toasts_[i];
    const auto &layout = layouts[i];
    const auto &text = layout.text;
    const auto &lines = layout.lines;
    const size_t count = layout.shown;
    const int w = layout.width, bw = layout.button_width;
    const int extra = chrome + (bw ? bw + gap : 0);
    const Recti r{area.x + (area.w - w) / 2, y, w, layout.height};
    const uint32_t accent = t.level == LogLevel::Error ? u.theme.error : t.level == LogLevel::Warning ? u.theme.warning : u.theme.accent;
    u.frame(r, u.theme.button, accent, u.px(4));
    const int a = lh - u.px(4);
    const ui::Icon icon = t.level == LogLevel::Error ? ui::Icon::Error : t.level == LogLevel::Warning ? ui::Icon::Warning : ui::Icon::Info;
    u.draw_icon(icon, {r.x + pad, r.y + (r.h - a) / 2, a, a}, accent);
    const Recti tr{r.x + pad + lh, r.y, w - extra, r.h};
    int ty = tr.y + (tr.h - int(count) * lh) / 2;
    for (size_t line = 0; line < count; ++line, ty += lh) {
      const auto [start, end] = lines[line];
      if (line + 1 == count && count < lines.size())
        u.canvas.text_ellipsis(u.font, tr.x, ty, tr.w, text.substr(start, end - start) + "...", u.theme.text_bright);
      else
        u.canvas.text(u.font, tr.x, ty, text.c_str() + start, end - start, u.theme.text_bright);
    }
    ToastRects rects;
    rects.frame = r, rects.text = tr, rects.key = t.text, rects.notice = bw ? t.notice : 0;
    if (u.record_buttons) u.button_rects["toast:" + t.text] = r;  // (for the tests: a toast hovered or clicked by its text)
    if (bw) {
      const Recti fb{r.right() - pad - bw, r.y + (r.h - min_h) / 2 + u.px(3), bw, min_h - u.px(6)};
      // Pointer presses were consumed in toasts_update. Also allow keyboard activation.
      if (artist126::ui126::draw_accessible_control(u, fb,
          {"notice." + std::to_string(t.notice), "Fix: " + t.fix_label, text, false, true}, ui::Icon::Play))
        notice_request(t.notice);
      // Give keyboard readers the same time to read the fix as pointer users.
      if (u.has_focus() && u.focus_rect() == fb) t.born = clock_now() - 0.5;
      rects.fix = fb;
    }
    toast_rects_.push_back(rects);
    y += r.h + gap;
  }
}

/* The HCI study's instrument: a line a toast, a fix clicked, a hint change, an undo step, a layout change. */
void Editor::hci_log(const std::string &line) {
  if (hci_log_path_.empty()) {
    const char *e = std::getenv("BLENDITY_HCI_LOG");
    hci_log_path_ = e && *e ? e : "-";
  }
  if (hci_log_path_ == "-") return;
  std::ofstream f(hci_log_path_, std::ios::app);
  f << strprintf("%.3f\t", clock_now()) << line << "\n";
}

void Editor::hci_log_poll() {
  if (!hci_started_) hci_started_ = true, hci_log("start");
  if (hci_log_path_ == "-") return;
  const std::string hint = statusbar_hint();
  if (hint != hci_last_hint_) hci_last_hint_ = hint, hci_log("hint\t" + hint);
  if (workspace_ != hci_last_layout_) hci_last_layout_ = workspace_, hci_log("layout\t" + workspace_);
  if (undo_serial_ != hci_last_undo_) {
    hci_last_undo_ = undo_serial_;
    if (!undo_.empty()) hci_log("undo\t" + undo_.back().label);
  }
}

}  // namespace bl
