// SPDX-License-Identifier: GPL-2.0-or-later
#include "hub_newproject.h"

#include "hub_open.h"
#include "hub_settings.h"
#include "hub_shell.h"
#include "../core/hub_projects.h"
#include "../core/hub_templates.h"
#include "../core/hub_versions.h"
#include "../core/launch.h"
#include "../core/net.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <future>
#include <memory>
#include <random>
#include <stdexcept>
#include <system_error>
#include <thread>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif


namespace bl::hub {
namespace disk = std::filesystem;

namespace {
struct PrivateCopy {
  disk::path folder, file;
  ~PrivateCopy() {
    std::error_code ec;
    if (!file.empty()) disk::remove(file, ec);
    if (!folder.empty()) disk::remove(folder, ec);
  }

  void stage(const std::string &prefs, const std::string &source) {
    const auto root = disk::u8path(prefs);
    const auto path = disk::u8path(source);
    if (!root.is_absolute() || !path.is_absolute() || !disk::is_regular_file(disk::symlink_status(path)))
      throw std::runtime_error("Choose a regular local package.");
    disk::create_directories(root);
    const auto temp = root / ("package-" + std::to_string(std::random_device{}()));
    if (!disk::create_directory(temp)) throw std::runtime_error("Could not reserve a private package folder.");
    folder = temp;
#ifndef _WIN32
    disk::permissions(folder, disk::perms::owner_all);
#endif
    const auto copy = folder / path.filename();
    disk::copy_file(path, copy);
    file = copy;
  }
};

#ifdef _WIN32
// Keep other writers and rename operations out from checksum verification through process exit.
struct ReadLock {
  HANDLE handle;
  explicit ReadLock(const disk::path &file)
      : handle(CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr)) {
    if (handle == INVALID_HANDLE_VALUE) throw std::runtime_error("Cannot lock the staged package.");
  }
  ~ReadLock() { CloseHandle(handle); }
};
#endif
}  // namespace

bool install_local_editor(RevisionJournal &journal, hub_install::Package package,
                          const hub_install::Installer &installer, std::string &error) try {
  PrivateCopy staged;
  staged.stage(package.preferences, package.path);
#ifdef _WIN32
  ReadLock lock(staged.file);
#endif
  package.path = staged.file.u8string();
  return hub_install::install(journal, package, installer, error);
} catch (const std::exception &e) {
  error = e.what();
  return false;
}

namespace {
enum class Operation { None, Full, Lite, Libraries, Disable, Restore };

struct Action {
  Operation kind = Operation::None;
  std::string version, path;
};

bool stable_number(const std::string &version) {
  if (version.empty() || version.size() > 96 || version.find_first_not_of("0123456789.") != version.npos ||
      std::count(version.begin(), version.end(), '.') != 2 || version.front() == '.' || version.back() == '.' ||
      version.find("..") != version.npos)
    return false;
  return true;
}

std::string trusted_sums(const std::string &version) {
  if (!stable_number(version)) throw std::runtime_error("Enter the stable release number, for example 1.2.7.");
  std::string sums, error;
  if (!net::get("https://github.com/EmilianoManaloIV/blendity/releases/download/v" + version +
                "/SHA256SUMS.txt", sums, &error))
    throw std::runtime_error("Cannot verify this release online. " + error);
  return sums;
}

bool native_install(const hub_install::Package &package, bool full, std::string &directory, std::string &error) {
  const auto dest = disk::u8path(package.preferences) / "programs" / package.version;
#ifdef _WIN32
  // Before versioned AppIds, two installers shared one uninstall entry even with different /DIR values.
  const auto parts = package.version;
  const auto first = parts.find('.'), last = parts.rfind('.');
  const auto major = std::stoul(parts.substr(0, first)), minor = std::stoul(parts.substr(first + 1, last - first - 1));
  const auto patch = std::stoul(parts.substr(last + 1));
  if (major == 0 || (major == 1 && (minor < 2 || (minor == 2 && patch < 7)))) {
    HKEY old = nullptr;
    const auto status = RegOpenKeyExW(HKEY_CURRENT_USER,
        LR"(Software\Microsoft\Windows\CurrentVersion\Uninstall\{6B0E3C1A-7D2F-4B8E-9C61-B1E2D0A5F347}_is1)",
        0, KEY_READ | KEY_WOW64_64KEY, &old);
    if (status == ERROR_SUCCESS) RegCloseKey(old);
    if (status != ERROR_FILE_NOT_FOUND && status != ERROR_PATH_NOT_FOUND) {
      error = "Cannot safely share a legacy uninstall entry. Choose a compatible editor.";
      return false;
    }
  }
#endif
  disk::create_directories(dest.parent_path());
  if (!disk::create_directory(dest)) {
    error = "The version folder already exists. Check it before retrying.";
    return false;
  }
  directory = dest.u8string();
#ifdef _WIN32
  const int code = sys::run_program({package.path, "/VERYSILENT", "/SUPPRESSMSGBOXES", "/NORESTART",
      "/CURRENTUSER", "/NOCLOSEAPPLICATIONS", "/NOICONS", "/TASKS=", "/DIR=" + directory,
      full ? "/TYPE=full" : "/TYPE=lite"});
  if (code != 0 || !disk::is_regular_file(dest / "Blendity.exe") ||
      (full && !disk::is_regular_file(dest / "Blendity-full.exe"))) {
    error = "Setup did not finish as requested. Check " + directory;
    return false;
  }
#else
  (void)full;
  disk::copy_file(disk::u8path(package.path), dest / "Blendity");
  disk::permissions(dest / "Blendity", disk::perms::owner_exec, disk::perm_options::add);
#endif
  return true;
}

std::string manage_libraries(const Action &action, const std::string &prefs) {
  if (action.version.empty() || action.version.find_first_not_of("0123456789.") != std::string::npos)
    throw std::runtime_error("Choose an installed stable release.");
  const auto tag = "v" + action.version;
  const auto dest = disk::u8path(prefs) / "libs" / tag;
  if (action.kind == Operation::Disable) {
    const auto saved = dest.parent_path() / (tag + ".disabled-" + std::to_string(std::random_device{}()));
    if (disk::u8path(action.path).lexically_normal() != (dest / launch::full_program_name()).lexically_normal() ||
        disk::exists(saved) || !disk::is_directory(disk::symlink_status(dest)) ||
        !disk::is_regular_file(dest / launch::full_program_name()))
      throw std::runtime_error("Refresh and check the downloaded library folder.");
    disk::rename(dest, saved);
    return "Downloaded libraries disabled. Retained in " + saved.u8string();
  }
  const auto sums = trusted_sums(action.version);
  const auto name = "blendity-libs-" + std::string(releases::platform()) + "-" + tag +
                    (std::string(releases::platform()) == "windows" ? ".zip" : ".tar.gz");
  const auto hash = releases::sum_for(sums, name);
  if (hash.empty() || disk::u8path(action.path).filename().u8string() != name)
    throw std::runtime_error("Choose the published archive " + name);
  PrivateCopy staged;
  staged.stage(prefs, action.path);
#ifdef _WIN32
  ReadLock lock(staged.file);
  const char *root = std::getenv("SystemRoot");
  const auto tar = fs::join(root ? root : "C:/Windows", "System32/tar.exe");
#else
  const std::string tar = "/usr/bin/tar";
#endif
  if (net::sha256_file(staged.file.u8string()) != hash)
    throw std::runtime_error("The archive does not match the published checksum.");
  const auto unpacked = staged.folder / "unpacked";
  disk::create_directories(dest.parent_path());
  if (disk::exists(dest) || !disk::create_directory(unpacked))
    throw std::runtime_error("Check the existing library folder before adding libraries.");
  if (sys::run_program({tar, "-xf", staged.file.u8string(), "-C", unpacked.u8string()}) != 0 ||
      !disk::is_regular_file(unpacked / launch::full_program_name()))
    throw std::runtime_error("Could not unpack the libraries. Check " + unpacked.u8string());
  disk::rename(unpacked, dest);
  return "Optional libraries installed for the next launch of " + action.version;
}

struct Completed {
  std::string message, restored;
};

Completed perform(const Action &action, RevisionJournal &journal, const std::string &prefs) {
  std::string error, restored;
  if (action.kind == Operation::Restore) {
    if (!hub_install::restore_backup(action.path, restored, error)) throw std::runtime_error(error);
    return {"Restored a separate project in " + restored, restored};
  }
  if (action.kind == Operation::Libraries || action.kind == Operation::Disable)
    return {manage_libraries(action, prefs), {}};
  for (const auto &editor : hub_editors::discover())
    if (editor.version == action.version) throw std::runtime_error("This version is already installed.");
  const auto revision = journal.record() ? journal.record()->confirmed.revision + 1 : 1;
  hub_install::Package package{prefs, action.version, action.path, trusted_sums(action.version), revision};
  auto installer = [&](const hub_install::Package &pkg, std::string &dir, std::string &why) {
    return native_install(pkg, action.kind == Operation::Full, dir, why);
  };
  if (!install_local_editor(journal, package, installer, error)) throw std::runtime_error(error);
  return {"Installed Blendity " + action.version + ". Choose it to open a project.", {}};
}


using hub_install::Backup;
using hub_versions::Status;

void caption(Page &p, const std::string &text) {
  for (const auto &span : p.ui.wrap_lines(text, std::max(1, p.layout.area.w)))
    p.ui.label(p.layout.row(), text.substr(span.first, span.second - span.first), p.ui.theme.text_bright);
}

struct Draft {
  std::string folder, error;
  project_settings::Store global;
  uint64_t last_frame = 0;
  bool loaded = false;
  int lighting = 0, performance = 0;
  hub_templates::Selection choice = hub_templates::defaults(hub_templates::templates[0]);
};

template<class Items, class Label, class Selected, class Choose>
void choices(Page &p, const Items &items, Label label, Selected selected, Choose choose) {
  std::vector<std::string> labels;
  for (const auto &item : items) labels.emplace_back(label(item));
  const auto cells = p.ui.button_cells(p.layout, labels, p.layout.row_h);
  for (size_t i = 0; i < labels.size(); ++i)
    if (p.ui.button(cells[i], labels[i], selected(items[i]))) choose(items[i]);
}

void rendering_source(Page &p, const Draft &d, const char *title, const char *key,
                      const char *preset, int &source) {
  const auto from_template = std::string(title) + "  " + preset + " (Template)";
  if (!d.global.has_override(key)) {
    caption(p, from_template);
    return;
  }
  const auto from_global = std::string(title) + "  " + d.global.get(key) + " (Global)";
  const char *options[] = {from_global.c_str(), from_template.c_str()};
  p.ui.combo(p.ui.id(key), p.layout.row(), source, options, 2);
}

bool create_project(Draft &d) {
  project_settings::Store defaults, settings;
  if (!read_preferences(defaults)) {
    d.loaded = false;
    return false;
  }
  // Another Hub can save new defaults while the artist is reviewing this draft.
  if (defaults.save() != d.global.save()) {
    d.global = defaults;
    d.lighting = d.performance = 0;
    d.error = "Global defaults changed. Review the updated settings before creating the project.";
    return false;
  }
  if (d.lighting == 1) defaults.reset("lighting");
  if (d.performance == 1) defaults.reset("performance");
  if (hub_templates::create(d.folder, d.choice, true, d.error) != hub_templates::Result::Created) return false;
  if (settings.read(d.folder)) {
    const auto original = settings.save();
    if (apply_defaults(defaults, settings) && (settings.save() == original || settings.write(d.folder))) return true;
  }
  d.error = "Project created, but global settings could not be applied. Review the folder before opening.";
  return false;
}

void new_project(Page &p, Draft &d) {
  using namespace hub_templates;
  auto &u = p.ui;
  if (!d.last_frame || d.last_frame + 1 != u.frame_number()) {
    project_settings::Store current;
    d.loaded = read_preferences(current);
    if (d.loaded && current.save() != d.global.save()) d.lighting = d.performance = 0;
    d.global = std::move(current);
  }
  d.last_frame = u.frame_number();
  caption(p, "Project folder");
  if (u.in.dropped.size() == 1) d.folder = u.in.dropped.front();
  u.text_field(u.id("Destination"), p.layout.row(), d.folder, nullptr, "Enter or drop a new or empty folder");
  if (p.window && u.button(p.layout.row(), "Browse Folders")) {
    std::string path;
    if (platform::folder_dialog(p.window, "Choose an empty folder", d.folder, path)) d.folder = path;
  }

  caption(p, "Template");
  choices(p, templates, [](const Preset &item) { return item.label; },
          [&](const Preset &item) { return d.choice.template_id == item.id; },
          [&](const Preset &item) {
            if (d.choice.template_id != item.id) d.choice = defaults(item);
          });
  caption(p, "Target platform");
  choices(p, platforms, [](const char *id) {
    const std::string value = id;
    if (value == "quest") return "Quest";
    if (value == "mobile") return "Mobile target";
    if (value == "standalone_vr") return "Standalone VR";
    if (value == "android") return "Android";
    if (value == "ios") return "iOS";
    return value == "desktop" ? "Desktop" : "Web";
  }, [&](const char *id) { return d.choice.target_platform == id; },
     [&](const char *id) { d.choice.target_platform = id; });
  caption(p, "Rendering");
  choices(p, renderers, [](const char *id) { return std::string(id) == "raster" ? "Raster" : "Path tracer"; },
          [&](const char *id) { return d.choice.renderer == id; },
          [&](const char *id) { d.choice.renderer = id; });
  if (d.loaded) {
    for (const auto &item : templates) {
      if (item.id != d.choice.template_id) continue;
      rendering_source(p, d, "Lighting", "lighting", item.lighting, d.lighting);
      rendering_source(p, d, "Performance", "performance", item.performance, d.performance);
    }
    if (u.button(p.layout.row(), "Create and Open Project") && create_project(d)) {
      p.open({d.folder, {}, p.request.scale});
      d = Draft{};
    }
  } else {
    caption(p, "Cannot read global defaults. Check Settings before creating this project.");
    if (u.button(p.layout.row(), "Reload Defaults")) d.last_frame = 0;
  }
  if (!d.error.empty()) caption(p, d.error);
  if (u.button(p.layout.row(), "Cancel")) {
    d = Draft{};
    p.navigate(Section::Projects);
  }
}

std::string official_release(const std::string &version) {
  std::string body;
  if (!net::get("https://api.github.com/repos/EmilianoManaloIV/blendity/releases/tags/v" + version,
                body, nullptr, 5)) return {};
  return body;
}

struct Inventory {
  std::vector<hub_editors::Editor> editors;
  hub_versions::Plan plan;
  std::future<std::vector<releases::Release>> releases_job;

  void check_original(ReleaseLookup lookup) {
    if (!lookup || plan.status != Status::Choose || plan.incompatible_original || !stable_number(plan.preferred)) return;
    // A slow network must not delay Cancel or a local choice. The job owns no page state.
    std::packaged_task<std::vector<releases::Release>()> job([lookup, version = plan.preferred] {
      return releases::parse("[" + lookup(version) + "]");
    });
    releases_job = job.get_future();
    try {
      std::thread(std::move(job)).detach();
    } catch (const std::system_error &) {
      releases_job = {};
    }
  }
};

struct Installations {
  explicit Installations(ReleaseLookup fetch) : lookup(fetch) {}
  ReleaseLookup lookup;
  startup::Request source, target;
  Inventory inventory;
  std::future<Inventory> scan;
  std::string prefs = hub_projects::preferences();
  RevisionJournal journal{hub_install::install_stream(prefs)};
  Action action;
  Completed completed;
  std::future<Completed> work;
  std::string version;
  std::future<std::string> copy;
  std::string error, backup;
  bool initialized = false, selected = false;

  void refresh(const startup::Request &request) {
    action = {};
    target = request;
    initialized = true;
    selected = false;
    error.clear();
    backup.clear();
    scan = std::async(std::launch::async, [folder = target.project, fetch = lookup] {
      Inventory result;
      result.editors = hub_editors::discover();
      if (folder.empty()) return result;
      // With no launch candidates H8 validates the project and returns its canonical root.
      const auto check = startup::dispatch_installed({folder, {}, 0}, {}, nullptr, false);
      if (check.prompt == startup::Prompt::Installations)
        result.plan = hub_versions::resolve(check.result.project, result.editors);
      result.check_original(fetch);
      return result;
    });
  }
};

template<class T>
bool pending(Page &p, std::future<T> &work, const char *message) {
  if (!work.valid() || work.wait_for(std::chrono::seconds(0)) == std::future_status::ready) return false;
  caption(p, message);
  const double wake = p.ui.time + 0.05;
  if (!p.ui.next_wakeup || p.ui.next_wakeup > wake) p.ui.next_wakeup = wake;
  return true;
}

void confirm_version(Page &p, Installations &s) {
  auto &plan = s.inventory.plan;
  const auto *editor = plan.selected();
  if (!editor) return;
  caption(p, "Use Blendity " + editor->version + " for this project?");
  const bool offer = plan.requires_backup_offer() && s.backup.empty();
  if (offer && p.ui.button(p.layout.row(), "Back up before upgrading")) {
    p.ui.redraw = true;
    s.copy = std::async(std::launch::async, [folder = s.target.project] {
      std::string backup, error;
      if (!hub_install::prepare_upgrade(folder, Backup::Copy, backup, error)) throw std::runtime_error(error);
      return backup;
    });
    return;
  }
  if (!s.backup.empty()) caption(p, "Backup saved in " + s.backup);
  if (p.ui.button(p.layout.row(), offer ? "Skip backup, remember and open" : "Remember and open")) {
    if (offer && !hub_install::prepare_upgrade(s.target.project, Backup::Skip, s.backup, s.error)) return;
    if (plan.remember()) {
      p.open(s.target);
      s.initialized = false;
    } else {
      s.error = "Could not save this choice. Refresh and check the project and editor.";
    }
  }
}

std::string version_label(const hub_editors::Editor &editor) {
  std::string description = "Blendity " + editor.version + (editor.current ? " (current)" : "");
  if (!editor.bundled_full.empty()) description += "    Bundled libraries";
  if (!editor.downloaded_full.empty()) description += "    Downloaded libraries";
  if (editor.bundled_full.empty() && editor.downloaded_full.empty()) description += "    No optional libraries";
  return description;
}

void package_picker(Page &p, Installations &s, const std::string &version) {
#if defined(_WIN32) || defined(__linux__)
  if (!p.window) return;
  Operation kind = Operation::None;
#ifdef _WIN32
  if (p.ui.button(p.layout.row(), "Install Full from local setup")) kind = Operation::Full;
  if (p.ui.button(p.layout.row(), "Install Lite from local setup")) kind = Operation::Lite;
#else
  if (p.ui.button(p.layout.row(), "Install local AppImage")) kind = Operation::Lite;
#endif
  std::string path;
  if (kind != Operation::None && platform::open_file_dialog(p.window, "Choose the official installer", {}, {}, path))
    s.action = {kind, version, path};
#else
  (void)p;
  (void)s;
  (void)version;
#endif
}

void library_actions(Page &p, Installations &s, const hub_editors::Editor &editor) {
  if (editor.current && releases::build_tag() != "v" + editor.version) return;
  p.ui.push_id(editor.executable.c_str());
  if (!editor.downloaded_full.empty()) {
    if (p.ui.button(p.layout.row(), "Disable downloaded libraries for " + editor.version))
      s.action = {Operation::Disable, editor.version, editor.downloaded_full};
  } else if (p.window && editor.bundled_full.empty() && p.ui.button(p.layout.row(), "Add local library archive")) {
    std::string path;
    if (platform::open_file_dialog(p.window, "Choose the official library archive", {}, {}, path))
      s.action = {Operation::Libraries, editor.version, path};
  }
  p.ui.pop_id();
}

void confirm_action(Page &p, Installations &s) {
  const auto kind = s.action.kind;
  const bool restore = kind == Operation::Restore, disable = kind == Operation::Disable;
  if (restore) caption(p, "Verify this backup and restore a separate copy?");
  else if (disable) caption(p, "Move downloaded libraries aside for the next launch of " + s.action.version + "?");
  else {
    const std::string what = kind == Operation::Libraries ? "optional libraries" :
                             kind == Operation::Full ? "Blendity Full" :
                             std::string(releases::platform()) == "windows" ? "Blendity Lite" : "Blendity";
    caption(p, "Install " + what + " for version " + s.action.version + "?");
    caption(p, "Blendity will check this file against the official release online before installing.");
  }
  caption(p, s.action.path);
  if (p.ui.button(p.layout.row(), restore ? "Restore a copy" : disable ? "Disable libraries" : "Verify and install")) {
    s.work = std::async(std::launch::async, perform, s.action, std::ref(s.journal), s.prefs);
    s.action = {};
    s.completed = {};
    s.error.clear();
    p.ui.redraw = true;
  }
  if (p.ui.button(p.layout.row(), "Cancel")) s.action = {};
}

void original_release(Page &p, Installations &s) {
  auto &plan = s.inventory.plan;
  if (plan.incompatible_original) {
    caption(p, "Blendity " + plan.preferred + " cannot read this project's newer settings. Choose a compatible editor.");
    return;
  }
  auto &job = s.inventory.releases_job;
  if (pending(p, job, "Checking the original release...")) return;
  if (job.valid()) {
    try {
      plan.check_releases(job.get());
    } catch (const std::exception &) {
      plan.check_releases({});
    }
  }
  if (!plan.install_original) {
    caption(p, "Could not confirm an installer for this platform. Check your connection or choose a compatible editor.");
    if (stable_number(plan.preferred) && p.ui.button(p.layout.row(), "Retry release check")) {
      s.inventory.check_original(s.lookup);
      p.ui.redraw = true;
    }
    return;
  }
  caption(p, "We recommend installing Blendity " + plan.preferred + ". You can also choose a compatible editor.");
  if (p.ui.button(p.layout.row(), "View Blendity " + plan.preferred + " release"))
    fs::open_external("https://github.com/EmilianoManaloIV/blendity/releases/tag/v" + plan.preferred);
  package_picker(p, s, plan.preferred);
}

void version_choices(Page &p, Installations &s) {
  auto &plan = s.inventory.plan;
  caption(p, s.target.project);
  if (plan.status == Status::Error) {
    caption(p, "Cannot read this project's version settings.");
    return;
  }
  caption(p, plan.preferred.empty() ? "Default editor" : "Preferred version  " + plan.preferred);
  if (s.selected) {
    confirm_version(p, s);
    return;
  }
  if (plan.status == Status::Choose && !plan.preferred.empty()) original_release(p, s);
  for (const auto &editor : plan.options) {
    p.ui.push_id(editor.executable.c_str());
    if (p.ui.button(p.layout.row(), "Choose " + version_label(editor))) {
      s.selected = plan.select(editor.executable);
      if (!s.selected) s.error = "Editor unavailable. Refresh the list.";
    }
    p.ui.pop_id();
  }
}

void installed(Page &p, Installations &s) {
  const auto &inventory = s.inventory;
  caption(p, "Installed versions and optional libraries");
  if (inventory.editors.empty()) caption(p, "No installed editor found.");
  const bool details = p.advanced_toggle();
  for (const auto &editor : inventory.editors) {
    caption(p, version_label(editor));
    library_actions(p, s, editor);
    if (!details) continue;
    p.ui.label(p.layout.row(), editor.executable);
    if (!editor.bundled_full.empty()) p.ui.label(p.layout.row(), editor.bundled_full);
    if (!editor.downloaded_full.empty()) p.ui.label(p.layout.row(), editor.downloaded_full);
  }
  if (p.window && (inventory.plan.status != Status::Choose || inventory.plan.preferred.empty())) {
#if defined(_WIN32) || defined(__linux__)
    caption(p, "Install a separate version");
    p.ui.text_field(p.ui.id("Release number"), p.layout.row(), s.version, nullptr, "Version number, e.g. 1.2.7");
    package_picker(p, s, s.version);
#endif
  }
  if (p.ui.button(p.layout.row(), "View editor releases on GitHub"))
    fs::open_external("https://github.com/EmilianoManaloIV/blendity/releases");
  if (p.ui.button(p.layout.row(), "View optional libraries on GitHub"))
    fs::open_external("https://github.com/EmilianoManaloIV/blendity/releases/tag/libraries");
}

void installations(Page &p, Installations &s) {
  if (pending(p, s.work, "Verifying and applying your selection...")) return;
  if (s.work.valid()) {
    try {
      s.completed = s.work.get();
      s.refresh(s.target);
    } catch (const std::exception &e) {
      s.error = e.what();
    }
  }
  if (pending(p, s.scan, "Finding installed editors...") || pending(p, s.copy, "Backing up project...")) return;
  try {
    if (s.scan.valid()) s.inventory = s.scan.get();
    if (s.copy.valid()) s.backup = s.copy.get();
  } catch (const std::exception &e) {
    s.error = e.what();
    s.inventory = {};
    s.selected = false;
  }
  // A new direct-open prompt supersedes any earlier project choice.
  if (!s.initialized || s.source.project != p.request.project || s.source.scene != p.request.scene) {
    s.completed = {};
    s.source = p.request;
    s.refresh(p.request);
    p.ui.redraw = true;
    return;
  }
  if (s.action.kind == Operation::None && p.ui.in.dropped.size() == 1)
    s.action = {Operation::Restore, {}, p.ui.in.dropped.front()};
  if (s.action.kind != Operation::None) {
    confirm_action(p, s);
    return;
  }
  if (!s.error.empty()) caption(p, s.error);
  if (!s.completed.message.empty()) caption(p, s.completed.message);
  if (!s.completed.restored.empty() && p.ui.button(p.layout.row(), "Open restored project"))
    p.open({s.completed.restored, {}, p.request.scale});
  if (!s.target.project.empty()) version_choices(p, s);
  if (s.copy.valid()) return;
  if (p.ui.button(p.layout.row(), "Cancel")) {
    s.initialized = false;
    p.navigate(Section::Projects);
    return;
  }
  if (p.ui.button(p.layout.row(), "Refresh installations")) s.refresh(s.target);
  if (p.window && p.ui.button(p.layout.row(), "Choose project folder")) {
    std::string path;
    if (platform::folder_dialog(p.window, "Choose a Blendity project", {}, path))
      s.refresh({path, {}, p.request.scale});
  }
  caption(p, "Drop an upgrade backup folder here to restore a separate copy.");
  if (p.window && p.ui.button(p.layout.row(), "Restore an upgrade backup")) {
    std::string path;
    if (platform::folder_dialog(p.window, "Choose the backup containing project and sha256", s.backup, path))
      s.action = {Operation::Restore, {}, path};
  }
  installed(p, s);
}

}  // namespace

DrawPage creation_page() {
  return creation_page(official_release);
}

DrawPage creation_page(ReleaseLookup lookup) {
  return [draft = Draft{}, versions = std::make_shared<Installations>(lookup)](Page &p) mutable {
    if (p.section == Section::NewProject) new_project(p, draft);
    else if (p.section == Section::Installations) installations(p, *versions);
  };
}

}  // namespace bl::hub
