// SPDX-License-Identifier: GPL-2.0-or-later
// The job tray (task 0253, ADR 0085 F2): every long job - the remesh, mesh-maps, baked-light, surface and skin workers,
// the lightmap and probe bake, the final render, MoonRay, the animation's frames and its video, a main-thread import -
// listed each frame from the state that already exists, drawn in the status bar's right slot with its progress, the
// time it has run and an estimate left, and one Cancel that reaches the job's own flag (Nielsen H1: visibility of
// system status; H3: user control). A job's end raises an Info toast with its time, so it is seen from anywhere.
#include "editor.h"
#include "version_control.h"

#include "../core/core.h"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace bl {

static float clamp01(float v) { return std::max(0.0f, std::min(1.0f, v)); }

static std::string mmss(double seconds) {
  const int t = (int)std::max(0.0, seconds);
  return strprintf("%d:%02d", t / 60, t % 60);
}

/* Round 354: the job still working on `g`'s mesh, by its tray label - "" when none is. `surfaces`: the surface paths
 * found when the export was asked for (a waiting export doesn't look them up every frame). */
std::string Editor::pending_job_on(GameObject &g, const std::vector<std::string> *surfaces) {
  if (sculpt_remesh_ && sculpt_remesh_->obj == g.id) return "Quad Remesh";
  if (skin_job_ && skin_job_->object == g.id) return skin_job_->label;
  if (meshmaps_job_ && meshmaps_job_->obj == g.id) return "Mesh Maps";
  if (mesh_job_ && mesh_job_->obj == g.id) return mesh_job_->label;  // (round 413)
  for (const auto &j : eval_jobs_)
    if (j->obj == g.id) return "Evaluating " + j->name;
  for (const auto &j : blockout_jobs_)  // (round 477)
    if (j->obj == g.id) return "Building " + j->name;
  if (!surface_job_) return "";
  if (surfaces) return std::find(surfaces->begin(), surfaces->end(), surface_job_->path) != surfaces->end() ? "Surface" : "";
  const ProceduralTexturePtr surface = surface_of(&g, nullptr);
  return surface && surface->asset_path == surface_job_->path ? "Surface" : "";
}

/* Round 354: each frame, the waiting exports whose objects no job works on any more go - or one whose Export Now was
 * pressed, said; the objects asked for, not what is selected now. */
void Editor::export_wait_poll() {
  for (size_t i = 0; i < export_waits_.size();) {
    ExportWait &w = export_waits_[i];
    std::vector<GameObject *> objs;
    std::string busy;
    for (uint64_t id : w.objects) {
      GameObject *g = scene_->find(id);
      if (!g) continue;
      objs.push_back(g);
      if (busy.empty()) busy = pending_job_on(*g, &w.surfaces);
    }
    if (!busy.empty() && !w.now) {
      i++;
      continue;
    }
    if (!busy.empty()) Log::warn("Export: %s written now, without waiting for %s (it had not finished)", fs::filename(w.path).c_str(), busy.c_str());
    const ExportWait go = w;
    export_waits_.erase(export_waits_.begin() + (std::ptrdiff_t)i);
    export_objects(objs, go.options, go.path);
  }
}

/* Review 354: the waiting exports dropped - their objects are another scene's now - and said. */
void Editor::export_waits_drop(const char *why) {
  for (const ExportWait &w : export_waits_) Log::warn("Export of %s dropped: %s", fs::filename(w.path).c_str(), why);
  export_waits_.clear();
}

/* Round 564: what the tray follows a job by - its key when it has one (a bake, whose label names its phase), else its label. */
static const std::string &job_key(const Editor::JobView &j) { return j.key.empty() ? j.label : j.key; }

/* The running jobs, newest state each frame; `started` from the tray's own record (jobs_poll). */
std::vector<Editor::JobView> Editor::jobs_running() {
  std::vector<JobView> jobs;
  auto add = [&](const std::string &label, float progress, std::function<void()> cancel, bool cancelled = false) {
    JobView j;
    j.label = label, j.progress = progress, j.cancellable = cancel != nullptr, j.cancel = std::move(cancel), j.cancelled = cancelled;
    jobs.push_back(std::move(j));
  };
  if (version_control_ && version_control_->busy()) {
    const auto state = version_control_;
    const auto id = state->operation_id;
    add(state->label, -1.0f, [state, id] { if (state->operation_id == id) state->cancel(); }, state->cancelled.load());
  }
  /* Review 354: a waiting export first, so the tray's buttons reach it - Cancel drops it, Export Now writes it at once. */
  for (const ExportWait &w : export_waits_) {
    const std::string label = w.label;
    add(label, -1.0f, [this, label] {
      const auto it = std::find_if(export_waits_.begin(), export_waits_.end(), [&](const ExportWait &e) { return e.label == label; });
      if (it == export_waits_.end()) return;
      Log::info("Export of %s cancelled", fs::filename(it->path).c_str());
      export_waits_.erase(it);
    });
    jobs.back().now = [this, label] {
      for (ExportWait &e : export_waits_) e.now = e.now || e.label == label;
    };
  }
  if (!busy_label_.empty()) add(busy_label_, -1.0f, nullptr);
  if (sculpt_remesh_)
    add("Quad Remesh", -1.0f, [this] { sculpt_remesh_->cancel.store(true, std::memory_order_relaxed); }, sculpt_remesh_->cancel.load(std::memory_order_relaxed));
  if (meshmaps_job_)
    add("Mesh Maps", meshmaps_job_->progress.load(std::memory_order_relaxed), [this] { meshmaps_cancel(); }, meshmaps_job_->cancel.load(std::memory_order_relaxed));
  if (bakelight_)
    add(bakelight_->gradient ? "Baked Gradient" : "Baked Light", bakelight_->progress.load(std::memory_order_relaxed),
        [this] { bakelight_->cancel.store(true, std::memory_order_relaxed); }, bakelight_->cancel.load(std::memory_order_relaxed));
  if (pkg_job_)  // (round 369)
    add("Unpacking " + fs::filename(pkg_job_->path), pkg_job_->progress.load(), [this] { pkg_job_->cancel.store(true); }, pkg_job_->cancel.load());
  if (gloss_job_)  // (round 485: the textures Unity materials read their gloss from, measured once)
    add("Reading Unity materials' gloss", gloss_job_->progress.load(), [this] { gloss_job_->cancel.store(true); }, gloss_job_->cancel.load());
  if (export_job_)  // (round 372)
    add("Writing " + fs::filename(export_job_->out), export_job_->progress.load(), [this] { export_job_->cancel.store(true); }, export_job_->cancel.load());
  if (surface_job_) add("Surface", -1.0f, nullptr);  // (no Cancel: the stack would be evaluated again at once)
  if (skin_job_) add(skin_job_->label, skin_job_->progress.load(), [this] { skin_job_->cancel = true; }, skin_job_->cancel.load());
  if (texbake_job_) add("Bake Textures", texbake_job_->progress.load(), [this] { texbake_cancel(); }, texbake_job_->cancel.load());  // (round 412)
  /* Round 413: the mesh operator, the slow stacks, the file jobs. */
  if (mesh_job_) add(mesh_job_->label, -1.0f, [this] { mesh_job_->cancel.store(true); }, mesh_job_->cancel.load());
  for (const auto &j : eval_jobs_) add("Evaluating " + j->name, -1.0f, nullptr);
  for (const auto &j : blockout_jobs_) add("Building " + j->name, -1.0f, nullptr);  // (round 477: no Cancel - the next change builds it again at once; the Blockout keeps its mesh meanwhile)
  if (save_job_) add("Saving " + fs::filename(save_job_->path), -1.0f, nullptr);
  if (shot_job_) add("Saving screenshot", -1.0f, nullptr);  // (round 418)
  if (open_job_) add("Opening " + fs::filename(open_job_->path), -1.0f, nullptr);
  if (import_job_) add("Reading " + fs::filename(import_job_->path), -1.0f, nullptr);
  if (file_export_job_) add("Writing " + fs::filename(file_export_job_->path), -1.0f, nullptr);
  if (baking_ && bake_job_) {  // (round 412: one job through its phases - the lightmaps with their progress, then the probes, volumes and reflection probes)
    const int phase = bake_job_->phase.load();
    add(phase == 0 ? "Baking lighting" : phase == 1 ? "Baking probes" : phase == 2 ? "Baking Light Volumes" : phase == 5 ? "Sending the bake to the card" : "Baking reflection probes", bake_job_->progress.load(),
        [this] { bake_cancel(); }, bake_job_->cancel.load());
    /* Round 564: one job from the first phase to the landing. Followed by its label, each phase was a job of its own that "ended"
     * when the next began - so a bake whose lightmaps took a second said "Baking lighting done" in a toast while its probes were
     * still baking, or (round 508) while its pages were still going up to the card and the views showed the old lighting. */
    jobs.back().key = kBakeJobKey;
  }
  if (rendering_ && mr_job_) {
    const float p = mr_job_->progress.load();
    add("MoonRay", p > 0.0f ? p : -1.0f, [this] { mr_job_->cancel.store(true); }, mr_job_->cancel.load());
  }
  else if (rendering_ && !ranim_.active && !seq_.active) {  // (an animation or a sequence is one job below, not a Render a frame)
    const RenderSettings &rs = scene_->render;
    const int target = std::max(1, render_preview_ ? rs.preview_samples : rs.samples);
    const bool traced = render_job_ && render_job_->traced;
    add(render_preview_ ? "Preview render" : "Render", traced ? std::min(1.0f, (float)render_samples() / (float)target) : -1.0f, [this] { render_stop(); });
  }
  /* Round 412 (ADR 0105: every worker in the tray): the threads that had none. */
  if (gpu_view_opening_.valid() && gpu_view_opening_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) add("Opening the GPU", -1.0f, nullptr);
  if (overlap_deferred_.key || (overlap_job_.valid() && overlap_job_.wait_for(std::chrono::seconds(0)) != std::future_status::ready))
    add("Overlap check", -1.0f, nullptr);
  if (unity_ids_job_ && unity_ids_job_->code.load() == -1000000) add("Unity: numbering the models' parts", -1.0f, nullptr);
  if (unity_lighting_job_ && unity_lighting_job_->code.load() == -1000000) add("Unity: reading its lightmaps", -1.0f, nullptr);
  if (blend_job_ && !blend_job_->done.load()) add("Blender: reading " + fs::filename(blend_job_->blend), -1.0f, nullptr);
  if (bridge_job_ && !bridge_job_->done.load()) add("Installing the Blender bridge", -1.0f, nullptr);
  if (ai_.job && !ai_.job->done.load()) add("AI Inbetween", -1.0f, nullptr);
  if (ai_.chore && !ai_.chore->done.load()) add("AI: " + ai_.chore->what, -1.0f, nullptr);
  if (ai_.tune && !ai_.tune->done.load()) {
    const int total = ai_.tune->total.load();
    add("AI fine-tuning", total > 0 ? (float)ai_.tune->progress.load() / (float)total : -1.0f, [this] { ai_.tune->cancel.store(true); }, ai_.tune->cancel.load());
  }
  if (body_.solve && !body_.solve->done.load()) add(body_.solve->kind, -1.0f, [this] { body_.solve->cancel.store(true); }, body_.solve->cancel.load());
  if (autopose_.prior && !autopose_.prior->done.load()) add("Loading the pose prior", -1.0f, nullptr);
  if (upd_.check && upd_.check->state.load() == UpdateCheck::Running) add("Checking for updates", -1.0f, nullptr);
  if (upd_.download && (upd_.download->state.load() == UpdateDownload::Running || upd_.download->state.load() == UpdateDownload::Verifying)) {
    const uint64_t total = upd_.download->total.load();
    add(upd_.download->state.load() == UpdateDownload::Verifying ? "Verifying the download" : "Downloading", total ? (float)upd_.download->done.load() / (float)total : -1.0f,
        [this] { upd_.download->cancel.store(true); }, upd_.download->cancel.load());
  }
  if (ranim_.active) {
    const int n = std::max(1, ranim_.last - ranim_.first + 1);
    add("Rendering animation", (float)(ranim_.frame - ranim_.first) / (float)n, [this] { stop_render_animation(); });
  }
  if (seq_.active) add("Rendering camera sequence", (float)seq_.index / (float)std::max<size_t>(1, seq_.cams.size()), [this] { stop_render_sequence(); });
  if (ranim_.encode) add("Encoding video", -1.0f, nullptr);  // (no Cancel: an external FFmpeg cannot be told)

  for (JobView &j : jobs) {
    const auto seen = std::find_if(jobs_seen_.begin(), jobs_seen_.end(), [&](const JobSeen &s) { return s.key == job_key(j); });
    if (seen != jobs_seen_.end()) j.started = seen->label == j.label ? seen->label_started : seen->started;  // (a phase the poll has not seen yet: the job's own start for a frame)
  }
  return jobs;
}

/* Each frame: a job seen for the first time is recorded (its start, the HCI log); one gone since the last frame ends
 * with an Info toast saying how long it took, or that it was cancelled. */
void Editor::jobs_poll() {
  const double now = clock_now();
  const std::vector<JobView> jobs = jobs_running();
  for (JobSeen &s : jobs_seen_) s.alive = false;
  for (const JobView &j : jobs) {
    const auto seen = std::find_if(jobs_seen_.begin(), jobs_seen_.end(), [&](const JobSeen &s) { return s.key == job_key(j); });
    if (seen != jobs_seen_.end()) {
      seen->alive = true;
      seen->cancelled = seen->cancelled || j.cancelled;  // (a cancel made another way - Esc, a console verb - counts)
      if (seen->label != j.label) seen->label = j.label, seen->label_started = now, hci_log("job\tphase " + j.label);  // (round 564: the same job, its next phase)
      continue;
    }
    jobs_seen_.push_back({j.label, now, j.cancelled, true, job_key(j), now, {}, false});
    auto &s = jobs_seen_.back();
    s.owner_reports = mesh_job_ && j.label == mesh_job_->label;
    // A background job need not belong to the current selection.
    const uint64_t target = j.label == "Mesh Maps" && meshmaps_job_ ? meshmaps_job_->obj :
                            j.label == "Quad Remesh" && sculpt_remesh_ ? sculpt_remesh_->obj :
                            j.label == "Bake Textures" && texbake_job_ ? texbake_job_->obj : 0;
    if (s.owner_reports) s.origin = mesh_job_->origin;
    else if (target) s.origin = notice_context(scene_->find(target));
    else {  // Do not traverse a potentially large selection for every unrelated tray item.
      s.origin.project = std::hash<std::string>{}(project_root_);
      s.origin.scene = scene_ ? scene_->serial : 0;
      s.origin.revision = notice_revision_;
    }
    hci_log("job\tstart " + job_key(j));
    if (!j.key.empty()) hci_log("job\tphase " + j.label);  // (its first phase)
  }
  for (size_t i = 0; i < jobs_seen_.size();) {
    if (jobs_seen_[i].alive) {
      i++;
      continue;
    }
    const JobSeen s = jobs_seen_[i];
    jobs_seen_.erase(jobs_seen_.begin() + (std::ptrdiff_t)i);
    jobs_end(s, now);
  }
}

/* A job that has left the tray: an Info toast saying how long it took or that it was cancelled, and the HCI log's line. */
void Editor::jobs_end(const JobSeen &s, double now) {
  const double secs = now - s.started;
  // A tray disappearance alone cannot establish whether a result was applied.
  // Do not copy arbitrary labels (paths, object names) into the session history.
  if (!s.owner_reports && s.label != "Preview render") {
    const char *name = "Background job";
    for (const char *safe : {"Mesh Maps", "Bake Textures", "Quad Remesh", "Generate Lighting", "Rendering animation",
                             "Encoding video", "Rendering camera sequence", "AI Inbetween", "Checking for updates"})
      if (s.key == safe) name = safe;
    if (s.key.rfind("Saving ", 0) == 0) name = "Save";
    if (s.key.rfind("Reading ", 0) == 0) name = "Import";
    if (s.key.rfind("Writing ", 0) == 0) name = "Export";
    remember_notice(s.origin, s.cancelled ? NoticeEnd::CancelRequested : NoticeEnd::Ended, name);
  }
  const char *end = s.cancelled ? "cancelled" : s.owner_reports ? "ended" : "done";
  /* A toast for a cancel, or for a job that ran a second or more; never for the Live Preview's renders. */
  const bool worth_a_toast = s.cancelled || (secs >= 1.0 && s.label != "Preview render");
  if (worth_a_toast) toast(LogLevel::Info, strprintf("%s %s in %.1f s", s.key.c_str(), end, secs));  // (round 564: the job's name, not its last phase's)
  hci_log(strprintf("job\t%s %s %.3f", end, s.key.c_str(), secs));
}

/* The tray in the status bar: the newest job's label, percentage, time run and estimate left, a bar behind the text
 * (a moving stripe for a job without a progress), "+N" for the others (all of them in the tooltip), and Cancel. Returns
 * the width taken, from `right_x` leftward. */
int Editor::draw_job_tray(int right_x, int y, int h, const std::vector<JobView> &jobs) {
  if (jobs.empty()) return 0;
  auto &u = ui_;
  const JobView &j = jobs.front();
  const double now = clock_now(), elapsed = j.started > 0.0 ? now - j.started : 0.0;
  std::string text = j.label;
  if (j.progress >= 0.0f) text += strprintf("  %d%%", (int)(clamp01(j.progress) * 100.0f));
  text += "  " + mmss(elapsed);
  if (j.progress >= 0.02f && j.progress < 1.0f) text += "  ~" + mmss(elapsed * (1.0 - j.progress) / j.progress) + " left";
  if (jobs.size() > 1) text += strprintf("  +%zu", jobs.size() - 1);
  const int bw = j.cancellable ? u.font.text_width("Cancel") + u.px(16) : 0;
  const int tw = u.font.text_width(text) + u.px(16);
  const int nw = j.now ? u.font.text_width("Export Now") + u.px(22) : 0;  // (review 354)
  const int w = tw + (bw ? bw + u.px(6) : 0) + u.px(12) + nw;
  /* Round 509: the tray is a row high (it was 14 px, the smallest target in the program) and its Export Now sits inside the
   * slot `w` takes from `right_x` leftward (it was drawn left of it, on the status hint). */
  const Recti bar{right_x - w + nw + u.px(6), y, tw, h};
  u.frame(bar, u.theme.well, u.theme.border, u.px(3));
  const Recti inner{bar.x + 1, bar.y + 1, bar.w - 2, bar.h - 2};
  if (j.progress >= 0.0f) u.canvas.fill_rect({inner.x, inner.y, (int)((float)inner.w * clamp01(j.progress)), inner.h}, u.theme.progress);  // (task 0261: the theme's, under text_bright)
  else {
    const int sw = std::max(1, inner.w / 4), sx = (int)(std::fmod(now * 0.5, 1.0) * (double)(inner.w - sw));
    u.canvas.fill_rect({inner.x + sx, inner.y, sw, inner.h}, u.theme.progress);
  }
  u.label(bar, text, u.theme.text_bright, ui::Align::Center);
  u.mark_widget(bar);
  std::string all;
  for (const JobView &k : jobs) {
    if (!all.empty()) all += "\n";
    all += k.label + (k.progress >= 0.0f ? strprintf("  %d%%", (int)(clamp01(k.progress) * 100.0f)) : std::string("  (no progress to show)")) + "  " +
           mmss(k.started > 0.0 ? now - k.started : 0.0);
  }
  u.tooltip(all + "\nOpen Actions in Console to review recent jobs.");
  if (u.hovered(bar) && u.in.pressed[0]) {
    u.consume_click();
    defer([this] { console_actions_ = true; dock_open(WindowKind::Console); });
  }
  if (u.record_buttons) u.button_rects["job:tray"] = bar;
  if (bw) {
    const Recti cb{bar.right() + u.px(6), y, bw, h};
    if (u.button(cb, "Cancel")) jobs_cancel(j.label);
    u.tooltip(j.now ? "Don't write this file (the job it waits for goes on)." : "Stop this job; what it made so far is dropped.");
    if (u.record_buttons) u.button_rects["job:Cancel"] = cb;
  }
  if (j.now) {  // (review 354: a waiting export's Export Now, left of the bar)
    const int nw = u.font.text_width("Export Now") + u.px(16);
    const Recti nb{bar.x - nw - u.px(6), y, nw, h};
    if (u.button(nb, "Export Now")) j.now();
    u.tooltip("Write the file at once, with the mesh as it is now (the job it waits for hasn't finished).");
    if (u.record_buttons) u.button_rects["job:Export Now"] = nb;
  }
  u.redraw = true;  // (the times and the stripe move)
  return w;
}

/* Cancel by label, from the tray or the console: the job's own flag, and the end toast says "cancelled". */
bool Editor::jobs_cancel(const std::string &label) {
  const std::vector<JobView> jobs = jobs_running();
  /* (Round 564: by its name or its phase's - the tray's Cancel sends the label it drew, which the worker may have left since.) */
  const auto it = std::find_if(jobs.begin(), jobs.end(), [&](const JobView &j) { return j.label == label || job_key(j) == label; });
  if (it == jobs.end()) return false;
  if (!it->cancellable) {
    Log::warn("%s cannot be cancelled", label.c_str());
    return true;
  }
  for (JobSeen &s : jobs_seen_)
    if (s.key == job_key(*it)) s.cancelled = true;
  hci_log("job\tcancel " + job_key(*it));
  it->cancel();
  return true;
}

/* Round 564: a job cancelled another way than the tray's Cancel whose flag the poll will not see - a bake leaves the tray in the
 * call that cancels it (bake_cancel clears `baking_`), so without this its end read "done". The job ends here, not at the next
 * poll: a bake started again in the same frame (`bake cancel` then `bake start` from a script) is a new job with its own start,
 * not the cancelled one carried on (review). */
void Editor::jobs_note_cancelled(const std::string &key) {
  const auto it = std::find_if(jobs_seen_.begin(), jobs_seen_.end(), [&](const JobSeen &s) { return s.key == key; });
  if (it == jobs_seen_.end()) return;
  JobSeen s = *it;
  jobs_seen_.erase(it);
  s.cancelled = true;
  jobs_end(s, clock_now());
}

/* jobs | jobs cancel [label] */
void Editor::jobs_command(const std::vector<std::string> &t) {
  /* Round 437: `jobs async on|off` - a headless editor's renders, bakes and loads on workers as a window's are, so a
   * script measures the frames the window would have (a window's are always on workers). */
  if (t.size() > 1 && to_lower(t[1]) == "async") {
    if (t.size() > 2) async_jobs_ = to_lower(t[2]) == "on";
    return Log::info("jobs async: %s", jobs_async() ? "on (renders, bakes and loads run on workers)" : "off (a headless editor's jobs run in their frame)");
  }
  const std::vector<JobView> jobs = jobs_running();
  const bool cancel = t.size() > 1 && to_lower(t[1]) == "cancel";
  if (cancel && jobs.empty()) return Log::warn("jobs cancel: nothing is running");
  if (cancel) {
    std::string name;
    for (size_t i = 2; i < t.size(); i++) name += (name.empty() ? "" : " ") + t[i];
    if (name.empty()) name = jobs.front().label;
    if (!jobs_cancel(name)) Log::warn("jobs cancel: no job named '%s'", name.c_str());
    return;
  }
  if (jobs.empty()) return Log::info("jobs: nothing is running");
  const double now = clock_now();
  for (const JobView &j : jobs)
    Log::info("job: %s%s  %s%s", j.label.c_str(), j.progress >= 0.0f ? strprintf("  %d%%", (int)(clamp01(j.progress) * 100.0f)).c_str() : "",
              mmss(j.started > 0.0 ? now - j.started : 0.0).c_str(), j.cancellable ? "" : "  (cannot be cancelled)");
}

/* A main-thread job that blocks: its label in the tray for a frame first, then the work, two frames on. */
void Editor::busy(const std::string &label, std::function<void()> fn) {
  busy_label_ = label;
  ui_.redraw = true;
  defer([this, fn] {
    fn();
    busy_label_.clear();
  }, 2);
}

/* The final render stopped: what the Render window's Stop did, shared with the tray. */
void Editor::render_stop() {
  if (!rendering_) return;
  if (!render_job_) {  // (MoonRay's render: its own job has its own Cancel; the window's Stop ends the wait)
    rendering_ = false;
    render_status_ += "  (stopped)";
    return;
  }
  render_job_stop();  // (round 412: the worker stops at its next pass, pauses the cards and lands what it had, denoised)
  render_status_ += "  (stopping)";
}

}  // namespace bl
