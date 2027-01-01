// SPDX-License-Identifier: GPL-2.0-or-later
#include "hub_recovery.h"
#include "history_session.h"
#include <cstdlib>

#include "../core/hub_install.h"
#include "../core/hub_projects.h"
#include "../core/hub_recovery.h"
#include "../scene/scene.h"

#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <future>
#include <utility>

namespace bl::hub {
namespace {
namespace disk = std::filesystem;
namespace refs = reference_recovery;
using hub_recovery::Action;
using std::to_string;

thread_local RecoveryAccess next_access;

enum class View { Projects, Meshes, References };

struct Reference {
  refs::Entry entry;
  std::optional<uint64_t> bytes;
};

struct Data {
  std::string message;
  hub_recovery::Report report;
  hub_recovery::Result result;
  std::string backup, receipt;
  uint64_t bytes = 0;
  std::vector<LinkHistoryEntry> meshes;
  std::vector<Reference> references;
};

struct Recovery {
  RecoveryAccess access;
  View view = View::Projects;
  std::string prompt, folder, source, cache, file;
  std::optional<size_t> selected;
  Data data;
  std::future<Data> work;

  void reset(View v) {
    view = v;
    data = {};
    selected.reset();
    file.clear();
    folder.clear();
    source.clear();
  }

  template<class F> void start(F task) {
    try {
      work = std::async(std::launch::async, std::move(task));
    } catch (const std::system_error &e) {
      data.message = e.what();
    }
  }

  void inspect(const std::string &scene) {
    reset(View::Projects);
    start([scene] {
      Data out;
      out.report = hub_recovery::inspect(scene, hub_projects::preferences());
      out.message = out.report.error;
      if (out.message.empty()) out.bytes = disk::file_size(disk::u8path(out.report.scene));
      return out;
    });
  }
};

// Wrap paths even when they contain no whitespace. Keep UTF-8 sequences intact.
void line(Page &p, const std::string &value) {
  if (value.empty()) return;
  const int width = p.layout.area.w - p.layout.indent - p.ui.px(12);
  for (const auto &span : p.ui.wrap_lines(value, width))
    p.ui.label(p.layout.row(), value.substr(span.first, span.second - span.first));
}

bool button(Page &p, const char *name, bool selected = false) {
  return p.ui.button(p.layout.row(), name, selected);
}

Data preview_backup(const std::string &folder) {
  Data out;
  const auto root = disk::canonical(disk::u8path(folder));
  std::ifstream receipt(root / "sha256", std::ios::binary);
  std::string digest(64, ' ');
  if (!receipt.read(digest.data(), 64) || receipt.peek() != EOF ||
      digest.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos) {
    out.message = "Choose a complete upgrade backup.";
    return out;
  }
  for (const auto &item : disk::recursive_directory_iterator(root / "project")) {
    if (item.is_symlink()) {
      out.message = "The backup contains a link.";
      return out;
    }
    if (item.is_regular_file()) out.bytes += item.file_size();
  }
  out.backup = root.u8string();
  out.receipt = digest;
  return out;
}

void draw_backup(Page &p, Recovery &s) {
  const auto &d = s.data;
  line(p, d.backup);
  line(p, "Revision " + d.receipt + "  /  " + to_string(d.bytes) + " bytes");
  line(p, "The backup will be verified before copying.");
  line(p, "Destination: " + d.backup + ".restored-<first free number>");
  if (!button(p, "Restore as a separate project")) return;
  s.start([folder = d.backup, digest = d.receipt] {
    Data out;
    if (preview_backup(folder).receipt != digest)
      out.message = "The backup changed. Choose it again.";
    else if (hub_install::restore_backup(folder, out.result.project, out.message))
      out.message = "Project restored to a new folder.";
    return out;
  });
}

void dependencies(Page &p, Recovery &s) {
  const auto &r = s.data.report;
  for (const auto &asset : r.assets) line(p, "Required: " + asset);
  for (const auto &asset : r.missing) line(p, "Not found: " + asset);
  for (const auto &m : r.matches) {
    p.ui.push_id(m.project.c_str());
    line(p, m.project);
    if (!m.scene.empty()) line(p, "Matching scene: " + m.scene);
    for (const auto &asset : m.found) line(p, "Found: " + asset);
    for (const auto &asset : m.missing) line(p, "Missing: " + asset);
    if (button(p, "Use this project", s.folder == m.project)) s.folder = m.project;
    if (!m.found.empty() && button(p, "Copy missing assets from here", s.source == m.project))
      s.source = s.source == m.project ? "" : m.project;
    p.ui.pop_id();
  }
}

void draw_scene(Page &p, Recovery &s) {
  const auto &r = s.data.report;
  line(p, r.scene);
  line(p, "Revision " + to_string(r.fingerprint) + "  /  " + to_string(s.data.bytes) + " bytes");
  line(p, r.missing.empty() ? "No unresolved dependencies across searched folders." :
                             "Some dependencies could not be located.");
  dependencies(p, s);
  if (button(p, "Choose destination folder") && p.window) {
    std::string dir;
    if (platform::folder_dialog(p.window, "Project or empty folder", s.folder, dir)) s.folder = dir;
  }
  p.ui.text_field(p.ui.id("Project folder"), p.layout.row(), s.folder, nullptr, "Project or empty folder");
  if (s.folder.empty()) return;
  line(p, "Destination: " + s.folder);
  line(p, s.source.empty() ? "No assets will be copied." : "Import assets from: " + s.source);
  Action action = Action::Cancel;
  if (button(p, "Open with original project")) action = Action::Locate;
  if (button(p, "Import into existing project")) action = Action::Import;
  if (button(p, "Create project in empty folder")) action = Action::NewProject;
  if (action == Action::Cancel) return;
  s.start([r, action, folder = s.folder, source = s.source] {
    Data out;
    out.result = hub_recovery::recover(r, action, folder, action == Action::Locate ? "" : source);
    out.message = out.result.error;
    if (out.result.scene.empty()) {
      out.report = r;
      out.bytes = disk::file_size(disk::u8path(r.scene));
      out.result = {};
    }
    return out;
  });
}

void projects(Page &p, Recovery &s) {
  std::string path;
  line(p, "Drop a scene or an upgrade backup folder here.");
  if (p.ui.in.dropped.size() == 1) {
    path = p.ui.in.dropped.front();
    if (to_lower(fs::extension(path)) == ".scene") s.inspect(path);
    else {
      s.reset(View::Projects);
      s.start([path] { return preview_backup(path); });
    }
    return;
  }
  if (button(p, "Find a standalone scene") && p.window &&
      platform::open_file_dialog(p.window, "Find scene", "", {{"Scene", {".scene"}}}, path)) {
    s.inspect(path);
    return;
  }
  if (button(p, "Choose project backup") && p.window &&
      platform::folder_dialog(p.window, "Upgrade backup", "", path)) {
    s.reset(View::Projects);
    s.start([path] { return preview_backup(path); });
    return;
  }
  const auto &d = s.data;
  if (!d.result.project.empty()) {
    line(p, d.result.project);
    line(p, d.result.scene);
    for (const auto &asset : d.result.missing) line(p, "Still missing: " + asset);
    if (button(p, "Open recovered project")) p.open({d.result.project, d.result.scene, p.request.scale});
  } else if (!d.backup.empty()) draw_backup(p, s);
  else if (!d.report.scene.empty() && d.report.error.empty()) draw_scene(p, s);
}

void list_meshes(Recovery &s) {
  s.reset(View::Meshes);
  if (s.cache.empty()) return;
  s.start([cache = s.cache] {
    Data out;
    if (!LinkHistory(cache).list(out.meshes)) out.message = "Cannot read this mesh history.";
    else if (out.meshes.empty()) out.message = "No mesh backups in this folder.";
    return out;
  });
}

void mesh_actions(Page &p, Recovery &s, const LinkHistoryEntry &entry) {
  if (button(p, "Choose download file") && p.window) {
    std::string file;
    if (platform::save_file_dialog(p.window, "Save a new snapshot", "snapshot.bin",
                                   {{"Mesh snapshot", {".bin"}}}, file)) s.file = file;
  }
  p.ui.text_field(p.ui.id("Download path"), p.layout.row(), s.file, nullptr, "New file (absolute path)");
  if (!s.file.empty()) {
    line(p, "Download to: " + s.file);
    if (button(p, "Download without overwriting")) {
      s.start([cache = s.cache, entry, file = s.file] {
        Data out;
        LinkHistory history(cache);
        out.message = history_download(history, entry, file) ? "Downloaded to " + file :
                      "Download failed. Check the snapshot and choose an unused filename.";
        return out;
      });
      return;
    }
  }
  const bool bound = s.cache == s.access.cache && !s.access.destination.empty();
  std::string project;
  if (bound && !s.access.mesh && s.access.references) {
    for (auto dir = disk::u8path(s.access.destination).parent_path(); dir.has_relative_path(); dir = dir.parent_path()) {
      if (dir.filename() != "Assets") continue;
      const auto root = dir.parent_path().u8string();
      if (history_session::cache(hub_projects::preferences(), root) == s.cache) project = root;
      break;
    }
  }
  if (!bound || (!s.access.mesh && project.empty())) {
    line(p, "Restore requires the original project and its engine connection.");
    return;
  }
  line(p, "Restore target: " + s.access.destination + " / " + entry.change.stream);
  if (!project.empty()) line(p, "Opens this scene for confirmation in the Live Link panel. Pair the destination engine first.");
  std::optional<RestoreChoice> choice;
  if (button(p, "Restore in engine and pause sync for review")) choice = RestoreChoice::Review;
  if (button(p, "Restore in Blendity and engine and resume sync")) choice = RestoreChoice::Both;
  if (button(p, "Restore in engine until next geometry edit")) choice = RestoreChoice::EngineOnly;
  if (!choice) return;
  if (!project.empty()) {
    startup::Request target{project, s.access.destination, p.request.scale};
    target.review = std::make_shared<const MeshReview>(
        MeshReview{project, s.access.destination, s.cache, entry, *choice, s.access.scene_digest});
    p.open(target);
    return;
  }
  s.start([entry, access = s.access, mode = *choice] {
    Data out;
    const bool ok = access.mesh(entry, [&](HistoryRestore &restore, uint64_t revision,
                                           uint64_t generation, const HistoryRestore::Prepare &prepare) {
      LinkHistory history(access.cache);
      return restore.apply(history, entry, revision, mode, generation, prepare) == RevisionResult::Applied;
    });
    out.message = ok ? "Mesh restored." : "Could not restore this revision. Refresh mesh history.";
    return out;
  });
}

void meshes(Page &p, Recovery &s) {
  if (button(p, "Choose closed mesh cache") && p.window) {
    std::string folder;
    if (platform::folder_dialog(p.window, "Mesh history folder", s.cache, folder)) {
      s.cache = folder;
      list_meshes(s);
      return;
    }
  }
  if (s.cache.empty()) return;
  line(p, s.cache);
  if (button(p, "Refresh mesh history")) {
    list_meshes(s);
    return;
  }
  for (size_t i = 0; i < s.data.meshes.size(); ++i) {
    const auto &entry = s.data.meshes[i];
    line(p, entry.change.stream);
    line(p, "Revision " + to_string(entry.change.revision) + "  /  " + to_string(entry.bytes) +
            " bytes  /  Stored, verified on use");
    p.ui.push_id(entry.sha256.c_str());
    p.ui.push_id(static_cast<ui::Id>(i));
    if (button(p, "Select revision", s.selected == i)) {
      s.selected = i;
      s.file.clear();
    }
    if (s.selected == i) mesh_actions(p, s, entry);
    p.ui.pop_id();
    p.ui.pop_id();
    if (s.work.valid()) return;
  }
}

Data reference_list(const RecoveryAccess &access) {
  Data out;
  const bool ok = access.references([&](refs::Store &store, const RecoveryAccess::Size &size) {
    std::vector<refs::Entry> entries;
    if (!store.list(std::time(nullptr), entries)) return false;
    for (const auto &entry : entries)
      out.references.push_back({entry, size ? size(entry) : store.bytes(entry)});
    return true;
  });
  if (!ok) {
    out.references.clear();
    out.message = "Cannot read deleted references for this scene.";
  } else if (out.references.empty()) out.message = "No deleted references for this scene.";
  return out;
}

void references(Page &p, Recovery &s) {
  if (!s.access.references || s.access.destination.empty()) {
    line(p, "Deleted references require a project with a saved scene and its reference cache.");
    return;
  }
  line(p, "Destination: " + s.access.destination + " (Blendity reference only)");
  if (button(p, "Refresh deleted references")) {
    s.start([access = s.access] { return reference_list(access); });
    return;
  }
  for (const auto &row : s.data.references) {
    const auto &e = row.entry;
    line(p, e.placement);
    line(p, "Revision " + to_string(e.revision) + "  /  " +
            (row.bytes ? to_string(*row.bytes) + " bytes" : "Size unavailable"));
    if (e.state != refs::State::Recoverable) {
      line(p, e.state == refs::State::Review ? "Awaiting deletion review" : "Missing, retained in scene");
      continue;
    }
    if (e.expires <= static_cast<uint64_t>(std::time(nullptr))) {
      line(p, "Recovery period ended.");
      continue;
    }
    line(p, "Recoverable");
    if (!row.bytes) continue;
    p.ui.push_id(e.placement.c_str());
    const bool restore = button(p, "Restore reference");
    p.ui.pop_id();
    if (!restore) continue;
    s.start([access = s.access, row] {
      const bool ok = access.references([&](refs::Store &store, const RecoveryAccess::Size &size) {
        const auto bytes = size ? size(row.entry) : store.bytes(row.entry);
        return bytes == row.bytes && store.restore(row.entry, std::time(nullptr));
      });
      Data out = reference_list(access);
      out.message = std::string(ok ? "Reference restored. " : "Restore refused. ") + out.message;
      return out;
    });
    return;
  }
}

void draw(Page &p, Recovery &s) {
  if (s.work.valid()) {
    if (s.work.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
      line(p, "Working on recovery...");
      p.ui.next_wakeup = now_seconds() + 0.05;
      return;
    }
    try {
      s.data = s.work.get();
    } catch (const std::exception &e) {
      s.data = {};
      s.data.message = e.what();
    }
  }
  if (s.prompt != p.request.scene) {
    s.prompt = p.request.scene;
    s.reset(View::Projects);
    if (!s.prompt.empty()) s.inspect(s.prompt);
  }
  if (s.work.valid()) { p.ui.redraw = true; return; }
  if (button(p, "Project recovery", s.view == View::Projects) && s.view != View::Projects)
    s.reset(View::Projects);
  if (button(p, "Mesh history", s.view == View::Meshes) && s.view != View::Meshes) list_meshes(s);
  if (button(p, "Deleted references", s.view == View::References) && s.view != View::References) {
    s.reset(View::References);
    if (s.access.references && !s.access.destination.empty())
      s.start([access = s.access] { return reference_list(access); });
  }
  if (s.work.valid()) return;
  line(p, s.data.message);
  switch (s.view) {
    case View::Projects: projects(p, s); break;
    case View::Meshes: meshes(p, s); break;
    case View::References: references(p, s); break;
  }
  if (!s.work.valid() && button(p, "Cancel recovery")) {
    s.reset(View::Projects);
    s.prompt.clear();
    p.navigate(Section::Projects);
  }
}
}  // namespace

void bind_recovery(RecoveryAccess access) {
  next_access = std::move(access);
}

DrawPage recovery_page() {
  register_builtin_components();
  mesh_review.reset();
  auto state = std::make_shared<Recovery>();
  state->access = std::exchange(next_access, RecoveryAccess{});
  state->cache = state->access.cache;
  return [state, first = true](Page &p) mutable {
    if (first && state->cache.empty() && !state->access.mesh && !p.request.project.empty()) {
      const char *prefs = std::getenv("BLENDITY_PREFS_DIR");
      state->cache = history_session::cache(prefs ? prefs : fs::join(fs::home_dir(), ".blendity"),
                                            p.request.project);
    }
    first = false;
    draw(p, *state);
  };
}

}  // namespace bl::hub
