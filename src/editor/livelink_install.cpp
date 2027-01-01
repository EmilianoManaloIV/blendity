// SPDX-License-Identifier: GPL-2.0-or-later
// Install a Bridge (task 0278, ADR 0086): the Live Link window puts a bridge where its program finds it - Blender's
// extensions folder (enabled by Blender itself, in the background), a Unity project's Packages (an embedded package),
// a Godot project's addons (enabled in project.godot), an Unreal project's Plugins (enabled in the .uproject). The
// bridges come from the bridges folder beside Blendity (the installers carry it) or the repository's.
#include "editor.h"
#include "ll125/ll125_installer.h"

#include "../core/core.h"

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <thread>

namespace bl {

namespace {

/* "Blender 5.2" -> 5.2 as a number to compare; 0 when the name isn't one. */
double blender_folder_version(const std::string &name) {
  const std::string prefix = "Blender ";
  if (name.rfind(prefix, 0) != 0) return 0.0;
  return std::atof(name.c_str() + prefix.size());
}

}  // namespace

/* The bridges: BLENDITY_BRIDGES_DIR, beside the program (an installed Blendity), or the repository's. */
std::string Editor::bridges_dir() const {
  if (const char *env = std::getenv("BLENDITY_BRIDGES_DIR"); env && *env) return env;
  const std::string exe = fs::executable_dir();
  for (const std::string &d :
       {fs::join(exe, "bridges"), fs::join(exe, "../Resources/bridges"), fs::join(exe, "../../bridges"), fs::join(fs::current_dir(), "bridges")})
    if (fs::is_dir(fs::join(d, "unity"))) return d;
  return "";
}

/* Blender: BLENDITY_BLENDER, on the PATH, or the newest under Program Files (Windows) / Applications (macOS). */
std::string Editor::find_blender(std::string &version) const {
  version.clear();
  if (!blender_path_.empty() && fs::exists(blender_path_)) return blender_path_;  // (round 374: blender path <exe>)
  if (const char *env = std::getenv("BLENDITY_BLENDER"); env && *env) return env;
#ifdef _WIN32
  const char *pf = std::getenv("ProgramFiles");
  const std::string base = fs::join(pf ? pf : "C:/Program Files", "Blender Foundation");
  double best = 0.0;
  std::string found;
  for (const DirEntry &e : fs::list(base)) {
    const double v = blender_folder_version(e.name);
    const std::string exe = fs::join(fs::join(base, e.name), "blender.exe");
    if (!e.is_dir || v <= best || !fs::exists(exe)) continue;
    best = v, found = exe, version = e.name.substr(8);
  }
  if (!found.empty()) return found;
#elif defined(__APPLE__)
  if (fs::exists("/Applications/Blender.app/Contents/MacOS/Blender")) return "/Applications/Blender.app/Contents/MacOS/Blender";
#endif
  return sys::find_program("blender");
}

/* Where Blender 4.2+ looks for the user's extensions (BLENDER_USER_RESOURCES moves it, as Blender does). */
static std::string blender_extensions_dir(const std::string &version) {
  if (const char *env = std::getenv("BLENDER_USER_RESOURCES"); env && *env) return fs::join(env, "extensions/user_default");
#ifdef _WIN32
  const char *appdata = std::getenv("APPDATA");
  return fs::join(appdata ? appdata : "", "Blender Foundation/Blender/" + version + "/extensions/user_default");
#elif defined(__APPLE__)
  return fs::join(fs::home_dir(), "Library/Application Support/Blender/" + version + "/extensions/user_default");
#else
  return fs::join(fs::home_dir(), ".config/blender/" + version + "/extensions/user_default");
#endif
}

/* The version Blender says ("Blender 5.2.2 LTS" -> "5.2"), "" when it says none. Runs Blender: off the main thread. */
static std::string blender_version(const std::string &blender) {
  std::string out;
  sys::run_capture({blender, "--version"}, out, 60);
  const size_t at = out.find("Blender ");
  if (at == std::string::npos) return "";
  std::string v = out.substr(at + 8, out.find_first_not_of("0123456789.", at + 8) - at - 8);
  if (std::count(v.begin(), v.end(), '.') > 1) v = v.substr(0, v.rfind('.'));
  return v;
}

static ll125::BridgeResult blender_bridge(const std::string &bridges, const std::string &blender, ll125::BridgeAction action) {
  const auto version = blender_version(blender);
  if (version.empty()) return {false, "Could not determine Blender version"};
  const auto root = blender_extensions_dir(version);
  auto result = ll125::install_bridge(bridges, "blender", root, action, version, [&] {
    const std::vector<std::string> argv{blender,
                                        "-b",
                                        "--python-exit-code",
                                        "1",
                                        "--python-expr",
                                        "import bpy\n"
                                        "r = bpy.ops.preferences.addon_enable(module='bl_ext.user_default.blendity_livelink')\n"
                                        "assert 'FINISHED' in r, r\n"
                                        "assert 'FINISHED' in bpy.ops.wm.save_userpref()\n"};
    std::string out;

    return sys::run_capture(argv, out, 120) == 0;
  });
  if (result.ok && action != ll125::BridgeAction::Preview) result.message = "The Blender bridge is on in Blender " + version + " | " + result.message;
  return result;
}

static std::string bridge_label(std::string engine, ll125::BridgeAction action) {
  // The command already validated the four lowercase engine IDs.
  if (!engine.empty()) engine.front() = char(engine.front() - 'a' + 'A');
  using ll125::BridgeAction;
  const char *verb = action == BridgeAction::Preview ? "Inspecting" :
                     action == BridgeAction::Restore ? "Restoring" :
                     action == BridgeAction::Replace ? "Replacing" : "Installing";
  return std::string(verb) + " the " + engine + " bridge";
}

Editor::BridgeJob::BridgeJob(const std::string &engine, ll125::BridgeAction action)
    : label(bridge_label(engine, action)) {}

void Editor::bridge_job_poll() {
  if (!bridge_job_ || !bridge_job_->done) return;
  const std::shared_ptr<BridgeJob> job = std::move(bridge_job_);
  if (job->ok) {
    Log::add(LogLevel::Info, job->message);
    toast(LogLevel::Info, job->message);
  } else
    refuse(job->message, "", "");
}

/* Commands and picker clicks share validation. Opening a project never calls this. */
void Editor::livelink_install_command(const std::vector<std::string> &t) {
  using ll125::BridgeAction;
  size_t first = 2;
  BridgeAction action = BridgeAction::Install;
  if (first < t.size() && to_lower(t[first]) == "preview")
    action = BridgeAction::Preview, ++first;
  else if (first < t.size() && to_lower(t[first]) == "replace")
    action = BridgeAction::Replace, ++first;
  else if (first < t.size() && to_lower(t[first]) == "restore")
    action = BridgeAction::Restore, ++first;
  const std::string what = first < t.size() ? to_lower(t[first]) : "";
  std::string folder;
  for (size_t k = first + 1; k < t.size(); k++) folder += (k > first + 1 ? " " : "") + t[k];
  if ((what == "blender" && first + 1 != t.size()) ||
      (what != "blender" && (folder.empty() || (what != "unity" && what != "godot" && what != "unreal"))))
    return Log::warn("livelink install [preview|replace|restore] blender | unity|godot|unreal <project folder>");
  if (bridge_job_) return refuse("Bridge job still enabling or inspecting a bridge. Please wait.", "", "");
  const auto bridges = bridges_dir();
  if (bridges.empty()) return refuse("Install a Bridge: reinstall Blendity or set BLENDITY_BRIDGES_DIR", "", "");
  std::string version, blender;
  if (what == "blender") {
    blender = find_blender(version);
    if (blender.empty()) return refuse("Install Blender 4.2 or newer or set BLENDITY_BLENDER", "", "");
  }
  // Install a Bridge also accepts an existing package. Keep its backup and
  // replacement policy, but reserve the replacement label for an explicit request.
  auto job = std::make_shared<BridgeJob>(what, action);
  if (action == BridgeAction::Install) action = BridgeAction::Replace;
  bridge_job_ = job;
  auto run = [job, bridges, what, folder, action, blender] {
    const auto result = what == "blender" ? blender_bridge(bridges, blender, action) : ll125::install_bridge(bridges, what, folder, action);
    job->message = result.message;
    job->ok = result.ok;
    job->done = true;
  };
  if (what != "blender" && !jobs_async()) {
    run();
    bridge_job_poll();
    return;
  }
  std::thread(run).detach();
  toast(LogLevel::Info, job->label + "...");
}
/* The Live Link window's Install a Bridge row: Blender at once, the engines through a folder picker. */
void Editor::draw_bridge_install(ui::Layout &lay) {
  auto &u = ui_;
  for (const std::string verb : {"install", "preview", "restore"}) {
    const bool preview = verb == "preview", restore = verb == "restore";
    u.push_id(restore ? "bridge-restore" : preview ? "bridge-preview" : "bridge-install");
    u.label(lay.row(), restore ? "Restore Previous Bridge" : preview ? "Preview Bridge Changes" : "Install a Bridge", u.theme.text_bright);
    static const char *const kNames[] = {"Blender", "Unity Project...", "Godot Project...", "Unreal Project..."};
    static const char *const kIds[] = {"blender", "unity", "godot", "unreal"};
    static const char *const kTips[] = {"Install the Blender add-on into the Blender found on this computer and enable it.",
                                        "Choose a Unity project's folder: the package goes into its Packages and its manifest.",
                                        "Choose a Godot project's folder: the add-on goes into addons/ and is enabled in project.godot.",
                                        "Choose an Unreal project's folder: the plugin goes into Plugins/ and its .uproject lists it."};
    Recti r = lay.row(u.row_h() + u.px(4));
    /* Task 0293: two by two in a side pane, the labels whole. Round 509: and one a row where two do not fit (1.5x). */
    int widest = 0;
    for (const char *name : kNames) widest = std::max(widest, u.font.text_width(name));
    int cols = 4;
    while (cols > 1 && (r.w - u.px(6) * (cols - 1)) / cols < widest + u.px(8)) cols /= 2;
    const int w = (r.w - u.px(6) * (cols - 1)) / cols;
    for (int i = 0; i < 4; i++) {
      if (i > 0 && i % cols == 0) r = lay.row(u.row_h() + u.px(4));
      const Recti b{r.x + (i % cols) * (w + u.px(6)), r.y, w, r.h};
      if (u.record_buttons) u.button_rects["livelink:" + verb + " " + kIds[i]] = b;
      const bool hit = u.button(b, kNames[i]);
      u.tooltip(restore ? "Restore the most recent version. Choose an older backup in Hub > Live Link." :
                preview ? "Show engine and bridge versions and file changes without installing." :
                          std::string(kTips[i]) + " Reinstalls replace edits after backup. Keeps five copies.");
      if (!hit) continue;
      if (i == 0) {
        if (preview || restore) livelink_install_command({"livelink", "install", verb, "blender"});
        else livelink_install_command({"livelink", "install", "blender"});
        continue;
      }
      const std::string id = kIds[i],
                        title = std::string("Choose the ") + (kNames[i] + std::string()).substr(0, std::string(kNames[i]).find("...")) + " Folder";
      defer([this, id, title, verb] {
        std::string folder;
        const PathPick res = pick_folder(title, project_root_, folder);
        if (res == PathPick::Chosen) {
          if (verb == "install") livelink_install_command({"livelink", "install", id, folder});
          else livelink_install_command({"livelink", "install", verb, id, folder});
        }
        if (res == PathPick::Unavailable) picker_unavailable(title);
      });
    }
    u.pop_id();
  }
}
}  // namespace bl
