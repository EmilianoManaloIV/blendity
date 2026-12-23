// SPDX-License-Identifier: GPL-2.0-or-later
// Asset workflow (Unity: drop files into Assets / onto objects;
// Blender: File > Import, Image Texture node "Open", Material slots > Assign).
#include "../scene/unity_anim.h"  // (round 407)
#include "editor.h"
#include "../core/jobs.h"

#include "../core/core.h"
#include "../scene/animation.h"
#include "../scene/import.h"

#include <algorithm>
#include <cctype>
#include <sstream>
#include <filesystem>
#if defined(_WIN32)
#  include <windows.h>
#elif defined(__APPLE__)
#  include <stdio.h>
#elif defined(__linux__)
#  include <fcntl.h>
#  include <linux/fs.h>
#  include <sys/syscall.h>
#  include <unistd.h>
#endif
#include <unordered_map>
#include <unordered_set>

namespace bl {

namespace {
/* A file name from a material or model name: letters, digits, spaces, - _ . ( ) kept, anything else _. */
std::string safe_file_name(const std::string &name) {
  std::string s;
  for (char c : name) s += std::isalnum((unsigned char)c) || c == ' ' || c == '-' || c == '_' || c == '.' || c == '(' || c == ')' || (unsigned char)c >= 0x80 ? c : '_';
  while (!s.empty() && (s.back() == '.' || s.back() == ' ')) s.pop_back();
  return s.empty() ? std::string("Material") : s;
}

/* A clip's file name: nothing Windows refuses (Blender's stacks are "Armature|ArmatureAction"). */
std::string clip_file_name(std::string n) {
  for (char &ch : n)
    if (std::strchr("/\\:*?\"<>|", ch)) ch = '_';
  while (!n.empty() && (n.front() == '.' || n.front() == ' ')) n.erase(n.begin());
  while (!n.empty() && (n.back() == '.' || n.back() == ' ')) n.pop_back();
  return n.empty() ? std::string("Clip") : n;
}

bool same_file_content(const std::string &a, const std::string &b) {
  std::string x, y;
  return fs::read_file(a, x) && fs::read_file(b, y) && x == y;
}

/* `dir/name`, or `dir/name 2.ext`... when another file of that name is there already. */
std::string free_name(const std::string &dir, const std::string &file, const std::vector<std::string> &taken) {
  std::string p = fs::join(dir, file);
  for (int k = 2; fs::exists(p) || std::find(taken.begin(), taken.end(), p) != taken.end(); k++)
    p = fs::join(dir, fs::stem(file) + " " + std::to_string(k) + fs::extension(file));
  return p;
}
}  // namespace

const std::vector<std::string> &Editor::image_assets() {
  if (ui_.time - image_assets_time_ < 3.0) return image_assets_;
  image_assets_time_ = ui_.time;
  image_assets_.clear();
  std::function<void(const std::string &, int)> scan = [&](const std::string &dir, int depth) {
    if (depth > 6) return;
    for (auto &e : fs::list(dir)) {
      std::string p = fs::join(dir, e.name);
      if (e.is_dir) scan(p, depth + 1);
      else if (image_extension_supported(fs::extension(e.name))) image_assets_.push_back(make_asset_relative(p));
    }
  };
  scan(assets_dir_, 0);
  std::sort(image_assets_.begin(), image_assets_.end());
  return image_assets_;
}

std::vector<MaterialPtr> Editor::scene_materials() {
  std::vector<MaterialPtr> out;
  std::unordered_set<const Material *> seen;
  scene_->for_each_ordered([&](GameObject &g, int) {
    if (auto *mr = g.get<MeshRenderer>())
      for (auto &m : mr->materials)
        if (m && seen.insert(m.get()).second) out.push_back(m);
  });
  return out;
}

static bool import_meshes_with_materials(ImportResult &r);  // (below, with the preview)

void Editor::import_model_file(const std::string &path, bool copy_into_assets) {
  if (fs::extension(path) == ".unitypackage") return (void)import_unity_package(path);  // (round 369: import <file>.unitypackage)
  if (fs::extension(path) == ".anim") return (void)import_unity_anim(path);  // (round 407: a Unity AnimationClip, or Blendity's own)
  if (fs::extension(path) == ".prefab" || fs::extension(path) == ".unity") return (void)import_unity_scene(path);  // (round 370)
  if (fs::extension(path) == ".tscn") return (void)import_godot_scene(path);  // (round 373)
  if (fs::extension(path) == ".blend") return (void)import_blend(path);  // (round 374: through Blender)
  if (fs::extension(path) == ".blendity-snapshot" || fs::filename(path) == "snapshot.json") return (void)import_snapshot(path);  // (round 374)
  if (motion_extension_supported(fs::extension(path))) return import_motion_file(path);  // (a motion: onto a character)
  if (import_preview_pref_ && (ipv_force_ || !headless_) && begin_import_preview(path, copy_into_assets)) return;  // (task 0152: the dialog first)
  if (jobs_async()) return (void)import_job_start(path, copy_into_assets, false, -1);  // (round 413: read on a worker)
  ScopedTimer t;
  ImportResult r;
  if (!import_model(path, r)) {
    Log::error("Import failed (%s): %s", fs::filename(path).c_str(), r.error.c_str());
    return;
  }
  finish_import(path, copy_into_assets, r, t, ImportOutline::Keep, 0.0f, false);
}

/* Round 413 (ADR 0107): the model read on a worker (the parse, the textures decoded); what follows - the preview, the
 * shading, the copies into Assets, the objects - runs on the main thread when it lands (import_landed). */
bool Editor::import_job_start(const std::string &path, bool copy_into_assets, bool preview, int shading) {
  if (import_job_) {  // (one read at a time: the file waits its turn - a dropped set imports one after the other)
    ipv_queue_.push_back({path, copy_into_assets});
    Log::info("Import: %s waits for %s to be read", fs::filename(path).c_str(), fs::filename(import_job_->path).c_str());
    return true;
  }
  auto job = std::make_unique<ImportJob>();
  job->path = path, job->copy_into_assets = copy_into_assets, job->preview = preview, job->shading = shading;
  /* Review 422: the copies on the worker only when no preview dialog is open - its Import copies on this thread and
   * could meet the worker's in the same folder. (A preview's own read queues behind this job, so none opens meanwhile.) */
  job->prepare = !preview && !ipv_.open;
  job->started = now_seconds();
  ImportJob *raw = job.get();
  raw->thread = std::thread([this, raw] {
    JobSystem::global().run_background([this, raw] {
      raw->ok = import_model(raw->path, raw->result);
      /* Round 422: no dialog to wait for - the copies into Assets made here, not in the landing frame. */
      if (raw->ok && raw->prepare) prepare_import_files(raw->path, raw->copy_into_assets, raw->result, raw->files);
    });
    raw->done.store(true, std::memory_order_release);
  });
  import_job_ = std::move(job);
  ui_.redraw = true;
  return true;
}

void Editor::import_job_poll() {
  if (!import_job_ || !import_job_->done.load(std::memory_order_acquire)) return;
  std::unique_ptr<ImportJob> job = std::move(import_job_);
  if (job->thread.joinable()) job->thread.join();
  import_landed(*job);
}

void Editor::import_landed(ImportJob &j) {
  ScopedTimer t;
  t.start = j.started;
  if (!j.ok) Log::error("Import failed (%s): %s", fs::filename(j.path).c_str(), j.result.error.c_str());
  else if (j.preview) {
    if (begin_import_preview_with(j.path, j.copy_into_assets, j.result)) return;  // (the dialog: the queue drains when it closes)
    finish_import(j.path, j.copy_into_assets, j.result, t, ImportOutline::Keep, 0.0f, false);  // (nothing to look at: the plain import)
  }
  else if (j.shading >= 0) {
    import_meshes_with_materials(j.result);
    std::vector<std::string> originals;
    for (const MaterialPtr &m : j.result.materials) originals.push_back(m ? save_material_text(*m) : std::string());
    apply_import_shading(j.result.materials, originals, j.shading);
    finish_import(j.path, j.copy_into_assets, j.result, t, ImportOutline::Keep, 0.0f, j.shading != 0, {}, &j.files);
  }
  else finish_import(j.path, j.copy_into_assets, j.result, t, ImportOutline::Keep, 0.0f, false, {}, &j.files);
  if (ipv_.open || ipv_queue_.empty()) return;
  const std::pair<std::string, bool> next = ipv_queue_.front();  // (the next file's turn, on every path - a failure too)
  ipv_queue_.erase(ipv_queue_.begin());
  import_model_file(next.first, next.second);
}


/* The console's import <file> <shading> (task 0152): the shading applied and the import finished at once, no dialog. */
void Editor::import_with_shading(const std::string &path, bool copy_into_assets, int shading) {
  if (motion_extension_supported(fs::extension(path))) return import_motion_file(path);  // (a motion has no materials to shade)
  if (jobs_async()) return (void)import_job_start(path, copy_into_assets, false, shading);  // (round 413: read on a worker)
  ScopedTimer t;
  ImportResult r;
  if (!import_model(path, r)) {
    Log::error("Import failed (%s): %s", fs::filename(path).c_str(), r.error.c_str());
    return;
  }
  import_meshes_with_materials(r);
  std::vector<std::string> originals;
  for (const MaterialPtr &m : r.materials) originals.push_back(m ? save_material_text(*m) : std::string());
  apply_import_shading(r.materials, originals, shading);
  finish_import(path, copy_into_assets, r, t, ImportOutline::Keep, 0.0f, shading != 0);
}

/* The preview's Outline switch on the imported objects: the file's own left alone, every outline removed, or one of
 * this width on every mesh (over a file's own). */
static void import_outlines(const std::vector<GameObject *> &objects, ImportOutline mode, float width) {
  if (mode == ImportOutline::Keep) return;
  for (GameObject *g : objects) {
    if (!g || !g->get<MeshRenderer>()) continue;
    Outline *ol = g->get<Outline>();
    if (mode == ImportOutline::Off) {
      if (ol) g->remove_component(ol);
      continue;
    }
    if (!ol) ol = g->add<Outline>();
    ol->thickness = width;
    ol->world_space = true;
  }
}

/* Unity copies imported files into Assets: the model into Assets/Meshes (when it comes from outside the project, or
 * dropped), its textures into Assets/Textures/<model> (any not in the project yet: embedded ones, ones beside a model
 * elsewhere), and its materials into Assets/Materials/<model>, pointing at the copies (task 0134). Files only - no
 * scene, no materials touched: the import's worker runs it (round 422). */
void Editor::prepare_import_files(const std::string &path, bool copy_into_assets, const ImportResult &r, ImportFiles &out) {
  std::vector<std::string> sources{path};
  if (copy_into_assets || !inside_assets(path)) sources.push_back(copy_model_into_assets(path));
  out.again = import_folder_reused(sources, fs::stem(path));
  out.model = import_folder(sources, fs::stem(path));
  out.tex_map.clear();
  copy_import_textures(r.textures, out.model, out.again, out.tex_map);
  out.ready = true;
}

static std::array<TextureRef *, 13> import_texture_refs(Material &m) {
  return {&m.base_map, &m.metallic_map, &m.roughness_map, &m.normal_map, &m.emission_map, &m.toon_ramp_map, &m.shade_map,
          &m.toon_shadow_bias_map, &m.toon_specular_map, &m.toon_rim_map, &m.face_shadow_map, &m.line_map, &m.hatch_map};
}

static std::string import_material_path(const Material &m, const std::string &model, std::unordered_set<std::string> &names) {
  const std::string base = safe_file_name(m.name.empty() ? model : m.name);
  std::string name = base;
  for (int k = 2; names.count(to_lower(name)); k++) name = base + " " + std::to_string(k);
  names.insert(to_lower(name));
  return "Assets/Materials/" + safe_file_name(model) + "/" + name + ".mat";
}

namespace {
namespace disk = std::filesystem;

bool source_files_error(std::string &error, const std::string &message) {
  error = message;
  return false;
}

std::string source_texture_path(const std::string &path, const std::string &project) {
  return disk::u8path(path).is_absolute() ? path : fs::join(project, path);
}

/* Unlike a lexical prefix, this rejects redirects that would put the files outside the project. */
bool source_owned_path(const std::string &root, const std::string &path) {
  std::error_code ec;
  const auto canonical = disk::weakly_canonical(disk::u8path(path), ec);
  if (ec) return false;
  const auto relative = canonical.lexically_relative(disk::u8path(root));
  return !relative.empty() && !relative.is_absolute() && *relative.begin() != "..";
}

bool source_rename_exclusive(const disk::path &from, const disk::path &to) {
#ifdef _WIN32
  return MoveFileExW(from.c_str(), to.c_str(), 0) != 0;
#elif defined(__APPLE__)
  return renamex_np(from.c_str(), to.c_str(), RENAME_EXCL) == 0;
#elif defined(__linux__) && defined(SYS_renameat2)
  return syscall(SYS_renameat2, AT_FDCWD, from.c_str(), AT_FDCWD, to.c_str(), RENAME_NOREPLACE) == 0;
#else
  return false;
#endif
}

struct SourcePublication {
  std::vector<std::string> files, folders;
  bool committed = false;

  ~SourcePublication() {
    if (committed) return;
    for (auto i = files.rbegin(); i != files.rend(); ++i) fs::remove_file(*i);
    for (auto i = folders.rbegin(); i != folders.rend(); ++i) fs::remove_file(*i);
  }

  bool folder(const std::string &path) {
    if (fs::is_dir(path)) return true;
    const std::string parent = fs::parent(path);
    if (parent.empty() || parent == path || fs::exists(path) || !folder(parent)) return false;
    std::error_code ec;
    if (!disk::create_directory(disk::u8path(path), ec)) return !ec && fs::is_dir(path);
    folders.push_back(path);
    return true;
  }

  bool publish(const std::string &staged, const std::string &path) {
    if (!folder(fs::parent(path))) return false;
    const auto from = disk::u8path(staged), to = disk::u8path(path);
    std::error_code ec;
    disk::create_hard_link(from, to, ec);
    // The stage shares the project volume. On filesystems without links, rename
    // without replacing any existing file and without a main-thread copy.
    if (ec && (ec == std::errc::file_exists || !source_rename_exclusive(from, to))) return false;
    files.push_back(path);
    return true;
  }
};

bool source_record_fields(const std::string &text, std::string &key, std::string &value) {
  const auto split = text.find('\n');
  if (split == std::string::npos || !split || split + 1 >= text.size()) return false;
  key = text.substr(0, split);
  value = text.substr(split + 1);
  return key.find_first_of("\r\0", 0, 2) == std::string::npos && value.find_first_of("\r\n\0", 0, 3) == std::string::npos;
}

std::string source_record_name(char kind, const std::string &id) {
  return strprintf("%c_%016llx", kind, (unsigned long long)fnv1a(id.data(), id.size()));
}

bool source_asset_name(const std::string &name) {
  return !name.empty() && name != "." && name != ".." && fs::filename(name) == name &&
         name.find_first_of("/\\:*?\"<>|\r\n\0", 0, 12) == std::string::npos;
}

std::string physical_provider(const std::string &provider) {
  return provider.substr(0, provider.find(" > "));
}

std::string provider_chain(const std::string &provider) {
  const std::string file = physical_provider(provider);
  if (fs::extension(file) != ".vpk") return {};
  return to_lower(fs::filename(file) + provider.substr(file.size()));
}

struct WorkshopProvider {
  std::string item, chain;
};

WorkshopProvider workshop_provider(const std::string &provider) {
  const std::string physical = physical_provider(provider);
  std::vector<std::string> parts;
  for (const auto &part : disk::u8path(physical).relative_path()) parts.push_back(to_lower(part.u8string()));
  auto id = [](const std::string &part) {
    return !part.empty() && part.size() <= 20 &&
           std::all_of(part.begin(), part.end(), [](char c) { return c >= '0' && c <= '9'; });
  };
  for (size_t i = 0; i + 5 < parts.size(); ++i) {
    if (parts[i] != "steamapps" || parts[i + 1] != "workshop" || parts[i + 2] != "content" ||
        !id(parts[i + 3]) || !id(parts[i + 4])) continue;
    WorkshopProvider found;
    found.item = parts[i + 3] + "/" + parts[i + 4];
    for (size_t j = i + 5; j < parts.size(); ++j) found.chain += "/" + parts[j];
    found.chain += to_lower(provider.substr(physical.size()));
    return found;
  }
  return {};
}

bool source_provider_live(const std::string &provider, bool legacy) {
  const std::string path = physical_provider(provider);
  if (fs::exists(path)) return true;
  if (!legacy) return false;
  // Earlier markers case-folded the whole path, including native directory names.
  const auto target = disk::u8path(path);
  auto current = target.root_path();
  for (const auto &part : target.relative_path()) {
    std::error_code ec;
    if (disk::exists(current / part, ec)) {
      current /= part;
      continue;
    }
    bool match = false;
    for (disk::directory_iterator it(current, ec), end; !ec && it != end; it.increment(ec)) {
      if (to_lower(it->path().filename().u8string()) != part.u8string()) continue;
      if (match) return true;  // several case variants: don't guess that the source moved
      current = it->path();
      match = true;
    }
    if (!match) return false;
  }
  return !current.empty();
}

struct SourceOrigins {
  std::vector<std::string> providers;
  std::map<std::string, std::unordered_set<std::string>> fingerprints;
  bool legacy = false;
};

SourceOrigins source_origins(const std::string &materials, const std::string &virtual_path) {
  SourceOrigins out;
  const std::string metadata = fs::join(materials, ".source-assets");
  for (const auto &entry : fs::list(metadata)) {
    if (entry.is_dir || (!starts_with(entry.name, "p_") && !starts_with(entry.name, "f_"))) continue;
    std::string text, key, path;
    if (!fs::read_file(fs::join(metadata, entry.name), text) || !source_record_fields(text, key, path) || path != virtual_path ||
        source_record_name(entry.name[0], key) != entry.name) continue;
    if (entry.name[0] == 'p') out.providers.push_back(std::move(key));
    else {
      const auto split = key.rfind('\t');
      if (split != std::string::npos && split + 1 < key.size())
        out.fingerprints[key.substr(0, split)].insert(key.substr(split + 1));
    }
  }
  if (fs::is_dir(metadata)) return out;

  out.legacy = true;
  std::string text;
  if (!fs::read_file(fs::join(materials, ".import-source"), text)) return out;
  const std::string suffix = "/" + to_lower(virtual_path);
  std::istringstream lines(text);
  for (std::string line; std::getline(lines, line);) {
    if (line.size() <= suffix.size() || line.compare(line.size() - suffix.size(), suffix.size(), suffix) != 0) continue;
    const std::string provider = line.substr(0, line.size() - suffix.size());
    if (disk::u8path(physical_provider(provider)).is_absolute()) out.providers.push_back(provider);
  }
  return out;
}

bool source_snapshot_name(const std::string &name, const std::string &stem) {
  if (name == stem) return true;
  const std::string prefix = stem + " ";
  return starts_with(name, prefix) && name.size() > prefix.size() &&
         std::all_of(name.begin() + prefix.size(), name.end(), [](char c) { return c >= '0' && c <= '9'; });
}

std::string source_snapshot_folder(const std::string &assets, const SourceEntry &entry, bool &again, std::string &error) {
  const std::string stem = safe_file_name(fs::stem(entry.virtual_path));
  const std::string materials = fs::join(assets, "Materials"), textures = fs::join(assets, "Textures");
  const std::string old_key = to_lower(fs::normalize(entry.provider + "/" + entry.virtual_path));
  const std::string chain = provider_chain(entry.provider);
  const auto workshop = workshop_provider(entry.provider);
  std::vector<std::string> exact, same_workshop, relocated;
  for (const auto &dir : fs::list(materials)) {
    if (!dir.is_dir || !source_snapshot_name(dir.name, stem)) continue;
    const std::string root = fs::join(materials, dir.name);
    const auto origins = source_origins(root, entry.virtual_path);
    bool match = false, live = false, workshop_match = false, verified_move = false;
    for (const std::string &provider : origins.providers) {
#ifdef _WIN32
      match |= to_lower(provider) == to_lower(entry.provider);
#else
      match |= provider == entry.provider;
#endif
      const auto previous_workshop = workshop_provider(provider);
      if (!workshop.item.empty() || !previous_workshop.item.empty()) {
        workshop_match |= workshop.item == previous_workshop.item && workshop.chain == previous_workshop.chain;
        continue;
      }
      live |= source_provider_live(provider, origins.legacy);
      if (entry.fingerprint.empty() || provider_chain(provider) != chain) continue;
      const auto prior = origins.fingerprints.find(provider);
      verified_move |= prior != origins.fingerprints.end() && prior->second.count(entry.fingerprint);
    }
    if (!match && (origins.legacy || origins.providers.empty())) {
      std::string marker;
      match = fs::read_file(fs::join(root, ".import-source"), marker) &&
              ("\n" + marker).find("\n" + old_key + "\n") != std::string::npos;
    }
    if (match) exact.push_back(dir.name);
    else if (workshop_match) same_workshop.push_back(dir.name);
    else if (verified_move && !live) relocated.push_back(dir.name);
  }

  const auto &identified = exact.empty() ? same_workshop : exact;
  if (identified.size() > 1) {
    error = "Several prior Source snapshots match " + entry.virtual_path + ". Select the original provider to keep its edits.";
    return {};
  }
  again = !identified.empty() || relocated.size() == 1;
  if (again) return identified.empty() ? relocated.front() : identified.front();

  for (int k = 1; k < 1000; ++k) {
    const std::string name = k == 1 ? stem : stem + " " + std::to_string(k);
    if (!fs::exists(fs::join(materials, name)) && !fs::exists(fs::join(textures, name))) return name;
  }
  error = "Cannot choose a project asset folder for " + entry.virtual_path;
  return {};
}

std::string source_name_family(std::string name, bool texture) {
  const std::string ext = fs::extension(name);
  name = to_lower(fs::stem(name));
  const auto number = name.rfind(' ');
  if (number != std::string::npos && number + 1 < name.size() &&
      std::all_of(name.begin() + number + 1, name.end(), [](char c) { return c >= '0' && c <= '9'; }))
    name.resize(number);
  // Source 2 used content-dependent staging basenames before their identity was recorded.
  if (texture && name.size() > 17 && name[name.size() - 17] == '-' &&
      std::all_of(name.end() - 16, name.end(), [](char c) { return std::isxdigit((unsigned char)c); }))
    name.resize(name.size() - 17);
  return name + ext;
}

struct SourceBindings {
  std::string directory;
  char kind;
  bool legacy;
  std::map<std::string, std::string> filenames;
  std::unordered_set<std::string> taken;
  std::map<std::string, std::vector<std::string>> old_families;
  std::unordered_map<std::string, std::string> legacy_claims;
  std::vector<std::string> legacy_inventory;

  std::string inventory_path(const std::string &metadata) const {
    return fs::join(metadata, kind == 'm' ? "legacy-materials" : "legacy-textures");
  }

  std::string inventory_text() const {
    std::string result;
    for (const auto &file : legacy_inventory) result += file + "\n";
    return result;
  }

  bool load(const std::string &metadata, std::string &error) {
    for (const auto &entry : fs::list(metadata)) {
      if (entry.is_dir || entry.name.size() != 18 || entry.name[0] != kind || entry.name[1] != '_') continue;
      std::string text, key, file;
      if (!fs::read_file(fs::join(metadata, entry.name), text) || !source_record_fields(text, key, file) ||
          !source_asset_name(file) || source_record_name(kind, key) != entry.name ||
          !taken.insert(to_lower(file)).second || !filenames.emplace(key, file).second)
        return source_files_error(error, "Invalid Source asset identity record: " + fs::join(metadata, entry.name));
    }
    const std::string inventory = inventory_path(metadata);
    if (legacy) {
      for (const auto &entry : fs::list(directory)) {
        if (entry.is_dir || !source_asset_name(entry.name)) continue;
        const std::string ext = fs::extension(entry.name);
        if (kind == 'm' ? ext != ".mat" : !image_extension_supported(ext)) continue;
        std::error_code ec;
        const auto type = disk::symlink_status(disk::u8path(fs::join(directory, entry.name)), ec);
        if (!ec && disk::is_regular_file(type)) legacy_inventory.push_back(entry.name);
      }
    }
    else if (fs::exists(inventory)) {
      std::string text;
      if (!fs::read_file(inventory, text)) return source_files_error(error, "Cannot read legacy Source inventory: " + inventory);
      std::unordered_set<std::string> seen;
      std::istringstream lines(text);
      for (std::string file; std::getline(lines, file);) {
        if (!source_asset_name(file) || !seen.insert(file).second)
          return source_files_error(error, "Invalid legacy Source inventory: " + inventory);
        legacy_inventory.push_back(std::move(file));
      }
    }
    for (const auto &file : legacy_inventory) old_families[source_name_family(file, kind == 't')].push_back(file);
    return true;
  }

  bool choose(const std::string &id, const std::string &preferred, std::string &filename, std::string &error) {
    if (auto identified = filenames.find(id); identified != filenames.end()) {
      filename = identified->second;
      return true;
    }

    const std::string family = source_name_family(preferred, kind == 't');
    const auto prior = old_families.find(family);
    const auto claimed = legacy_claims.find(family);
    if (claimed != legacy_claims.end() && claimed->second != id)
      return source_files_error(error, "Several legacy Source assets match " + preferred + " in " + directory +
                                        ". Their earlier assignments must be identified before reimport.");
    std::string available;
    size_t unclaimed = 0;
    if (prior != old_families.end()) {
      for (const auto &file : prior->second) {
        if (taken.count(to_lower(file))) continue;
        ++unclaimed;
        std::error_code ec;
        const auto type = disk::symlink_status(disk::u8path(fs::join(directory, file)), ec);
        if (!ec && disk::is_regular_file(type)) available = file;
      }
    }
    if (!available.empty() && unclaimed > 1)
      return source_files_error(error, "Several legacy Source assets match " + preferred + " in " + directory +
                                        ". Their earlier assignments must be identified before reimport.");
    if (!available.empty()) {
      filename = std::move(available);
      legacy_claims.emplace(family, id);
    }
    else {
      filename = preferred;
      for (int k = 2; taken.count(to_lower(filename)) || fs::exists(fs::join(directory, filename)); ++k)
        filename = fs::stem(preferred) + " " + std::to_string(k) + fs::extension(preferred);
    }
    taken.insert(to_lower(filename));
    filenames.emplace(id, filename);
    return true;
  }
};

std::string source_asset_id(const std::string &id, const std::string &preferred) {
  return id.empty() ? "name:" + to_lower(preferred) : "virtual:" + id;
}

bool valid_source_asset_id(const std::string &id) {
  return id.size() <= 4096 && id.find_first_of("\r\n\0", 0, 3) == std::string::npos;
}

}  // namespace

Editor::SourceImportStage::~SourceImportStage() {
  for (const std::string &file : files) fs::remove_file(file);
  if (!directory.empty()) fs::remove_file(directory);
}

bool Editor::SourceImportStage::open(std::string &error) {
  static std::atomic<uint64_t> sequence{0};
  for (int i = 0; i < 32; ++i) {
    const std::string path = fs::join(project, strprintf(".blendity-source-import-%llu",
        (unsigned long long)sequence.fetch_add(1, std::memory_order_relaxed)));
    std::error_code ec;
    if (disk::create_directory(disk::u8path(path), ec)) {
      directory = path;
      return true;
    }
    if (ec && ec != std::errc::file_exists) break;
  }
  return source_files_error(error, "Cannot stage Source import in " + project);
}

std::string Editor::SourceImportStage::next_file() {
  files.push_back(fs::join(directory, std::to_string(files.size())));
  return files.back();
}

bool Editor::stage_source_import_files(ImportResult &r, SourceImportStage &stage, std::string &error) {
  if (!stage.open(error)) return false;

  // Include every assigned material, even when a reader only attached it to a node.
  std::unordered_set<const Material *> seen;
  for (const MaterialPtr &material : r.materials) seen.insert(material.get());
  for (const ImportedNode &node : r.nodes)
    for (const MaterialPtr &material : node.materials)
      if (material && seen.insert(material.get()).second) r.materials.push_back(material);

  std::vector<std::string> textures = r.textures;
  for (const MaterialPtr &material : r.materials) {
    if (!material) continue;
    for (TextureRef *ref : import_texture_refs(*material))
      if (!ref->empty()) textures.push_back(ref->path);
  }

  std::unordered_set<std::string> seen_textures;
  const std::string assets = fs::join(stage.project, "Assets");
  for (const std::string &texture : textures) {
    const std::string path = source_texture_path(texture, stage.project);
    if (!seen_textures.insert(path).second) continue;
    std::error_code ec;
    if (!disk::is_regular_file(disk::u8path(path), ec))
      return source_files_error(error, "Cannot read Source texture: " + path);
    std::string staged;
    if (!source_owned_path(assets, path)) {
      staged = stage.next_file();
      if (!fs::copy_file(path, staged)) return source_files_error(error, "Cannot stage Source texture: " + path);
    }
    auto known = r.source_texture_ids.find(texture);
    if (known == r.source_texture_ids.end()) known = r.source_texture_ids.find(path);
    stage.textures.push_back({path, std::move(staged), known == r.source_texture_ids.end() ? std::string{} : known->second});
  }
  return true;
}

/* Snapshot publication runs on the editor thread. The marker is written last. A retry can
 * recognize a prior successful import and keep its edits without adopting canceled files. */
bool Editor::publish_source_import_files(const SourceEntry &entry, const ImportResult &r, SourceImportStage &stage,
                                         ImportFiles &out, std::string &error) {
  if (stage.project != project_root_) return source_files_error(error, "The project changed during Source import.");
  out.model = source_snapshot_folder(assets_dir_, entry, out.again, error);
  if (out.model.empty()) return false;
  const std::string materials = fs::join(assets_dir_, "Materials/" + out.model);
  const std::string textures = fs::join(assets_dir_, "Textures/" + out.model);
  const std::string metadata = fs::join(materials, ".source-assets");
  if (!source_owned_path(project_root_, metadata) || !source_owned_path(project_root_, textures))
    return source_files_error(error, "Cannot use the project assets for " + entry.virtual_path);

  const bool legacy = out.again && !fs::is_dir(metadata);
  SourceBindings material_bindings{materials, 'm', legacy}, texture_bindings{textures, 't', legacy};
  if (!material_bindings.load(metadata, error) || !texture_bindings.load(metadata, error)) return false;

  SourcePublication publication;
  auto write_new = [&](const std::string &path, const std::string &bytes) {
    const std::string file = stage.next_file();
    return fs::write_file(file, bytes) && publication.publish(file, path);
  };
  std::map<std::string, std::string> records;
  auto record = [&](char kind, const std::string &id, const std::string &value) {
    const std::string path = fs::join(metadata, source_record_name(kind, id));
    const std::string bytes = id + "\n" + value;
    std::string existing;
    if (fs::exists(path)) return fs::read_file(path, existing) && existing == bytes;
    const auto inserted = records.emplace(path, bytes);
    return inserted.second || inserted.first->second == bytes;
  };

  struct SourceMaterial {
    MaterialPtr material;
    std::string id, filename, relative;
    bool exists;
  };
  std::vector<SourceMaterial> planned_materials;
  std::unordered_set<std::string> claimed_materials, new_texture_paths, used_texture_paths;
  for (const MaterialPtr &material : r.materials) {
    if (!material || out.source_material_paths.count(material.get())) continue;
    const auto known = r.source_material_ids.find(material.get());
    const std::string preferred = safe_file_name(material->name.empty() ? out.model : material->name) + ".mat";
    const std::string id = source_asset_id(known == r.source_material_ids.end() ? std::string{} : known->second, preferred);
    std::string filename;
    if (!valid_source_asset_id(id)) return source_files_error(error, "Invalid Source material identity for " + preferred);
    if (!material_bindings.choose(id, preferred, filename, error)) return false;
    const std::string relative = "Assets/Materials/" + out.model + "/" + filename;
    const std::string destination = fs::join(project_root_, relative);
    if (!source_owned_path(project_root_, destination)) return source_files_error(error, "Invalid Source material path: " + destination);
    out.source_material_paths.emplace(material.get(), relative);
    if (!claimed_materials.insert(id).second) {
      if (known == r.source_material_ids.end() || known->second.empty())
        return source_files_error(error, "Source materials named " + preferred + " need distinct virtual identities.");
      continue;
    }
    const bool exists = fs::exists(destination);
    MaterialPtr asset = exists ? material_asset(relative) : material;
    if (!asset) return source_files_error(error, "Cannot use existing project material: " + destination);
    for (TextureRef *ref : import_texture_refs(*asset)) {
      if (ref->empty()) continue;
      const std::string path = source_texture_path(ref->path, stage.project);
      (exists ? used_texture_paths : new_texture_paths).insert(path);
    }
    planned_materials.push_back({material, id, filename, relative, exists});
  }

  std::unordered_map<std::string, std::string> claimed_textures;
  for (const auto &[path, staged, known] : stage.textures) {
    const bool required = planned_materials.empty() || new_texture_paths.count(path);
    if (staged.empty()) {
      if (required) out.tex_map.emplace(path, make_asset_relative(path));
      continue;
    }

    const std::string preferred = fs::filename(path);
    const std::string id = source_asset_id(known, preferred);
    if (!source_asset_name(preferred) || !valid_source_asset_id(id))
      return source_files_error(error, "Invalid Source texture identity or filename: " + preferred);
    if (!required) {
      const auto pinned = texture_bindings.filenames.find(id);
      const auto prior = texture_bindings.old_families.find(source_name_family(preferred, true));
      bool used = pinned != texture_bindings.filenames.end() && used_texture_paths.count(fs::join(textures, pinned->second));
      if (prior != texture_bindings.old_families.end()) {
        for (const auto &file : prior->second)
          used |= !texture_bindings.taken.count(to_lower(file)) && used_texture_paths.count(fs::join(textures, file));
      }
      if (!used) continue;
    }
    const auto claimed = claimed_textures.emplace(id, path);
    if (!claimed.second && known.empty() && claimed.first->second != path)
      return source_files_error(error, "Source textures named " + preferred + " need distinct virtual identities.");

    std::string filename;
    if (!texture_bindings.choose(id, preferred, filename, error)) return false;
    const std::string destination = fs::join(textures, filename);
    std::error_code ec;
    if (!source_owned_path(project_root_, destination) ||
        (!disk::is_regular_file(disk::u8path(destination), ec) && !publication.publish(staged, destination)))
      return source_files_error(error, "Cannot publish Source texture: " + destination);
    // A texture record is required even when a legacy file was adopted.
    if (!record('t', id, filename)) return source_files_error(error, "Cannot record Source texture: " + destination);
    out.tex_map.emplace(path, make_asset_relative(destination));
  }

  for (const SourceMaterial &item : planned_materials) {
    if (!item.exists) {
      Material copy = *item.material;
      copy.asset_path = item.relative;
      copy.foreign = false;
      copy.import_outline = 0.0f;
      for (TextureRef *ref : import_texture_refs(copy)) {
        if (ref->empty()) continue;
        const auto mapped = out.tex_map.find(source_texture_path(ref->path, stage.project));
        if (mapped == out.tex_map.end()) return source_files_error(error, "Missing staged Source texture: " + ref->path);
        ref->path = mapped->second;
      }
      if (!write_new(fs::join(project_root_, item.relative), save_material_text(copy)))
        return source_files_error(error, "Cannot publish Source material: " + item.relative);
    }
    if (!record('m', item.id, item.filename)) return source_files_error(error, "Cannot record Source material: " + item.relative);
  }

  if (!valid_source_asset_id(entry.provider) || !valid_source_asset_id(entry.virtual_path) ||
      !valid_source_asset_id(entry.fingerprint) || !record('p', entry.provider, entry.virtual_path) ||
      (!entry.fingerprint.empty() && !record('f', entry.provider + "\t" + entry.fingerprint, entry.virtual_path)))
    return source_files_error(error, "Cannot record Source import provider for " + entry.virtual_path);
  if (legacy) {
    records.emplace(material_bindings.inventory_path(metadata), material_bindings.inventory_text());
    records.emplace(texture_bindings.inventory_path(metadata), texture_bindings.inventory_text());
  }
  for (const auto &[path, bytes] : records)
    if (!write_new(path, bytes)) return source_files_error(error, "Cannot publish Source asset identity: " + path);
  if (!out.again) {
    const std::string marker = fs::join(materials, ".import-source");
    const std::string old_key = to_lower(fs::normalize(entry.provider + "/" + entry.virtual_path));
    if (!write_new(marker, old_key + "\n")) return source_files_error(error, "Cannot record Source import in " + materials);
  }
  publication.committed = true;
  out.ready = true;
  return true;
}


bool Editor::source_import_files_for_test(const SourceEntry &entry, ImportResult &result, bool publish, std::string &error) {
  error.clear();
  SourceImportStage stage;
  stage.project = project_root_;
  ImportFiles files;
  if (!stage_source_import_files(result, stage, error)) return false;
  if (!publish) return true;
  SourceEntry selected = entry;
  if (selected.fingerprint.empty() && fs::extension(physical_provider(selected.provider)) != ".vpk")
    selected.fingerprint = source_loose_fingerprint(selected.provider);
  if (!publish_source_import_files(selected, result, stage, files, error)) return false;
  import_material_assets(result, files.model, false, &files.source_material_paths);
  return true;
}

/* The rest of an import once the model is read (and, from the preview, its materials chosen): the copies into Assets
 * (made already on the import's worker when `prepared`), the .mat files, the objects (an Outline on each mesh when
 * `outline_width` is set), the clips. */
void Editor::finish_import(const std::string &path, bool copy_into_assets, ImportResult &r, ScopedTimer &t, ImportOutline outline, float outline_width,
                           bool rewrite_materials, const std::function<void(GameObject *root)> &before_commit, const ImportFiles *prepared) {
  ImportFiles files;
  if (prepared && prepared->ready) files = *prepared;
  else prepare_import_files(path, copy_into_assets, r, files);
  const std::unordered_map<std::string, std::string> &tex_map = files.tex_map;
  const std::string &model = files.model;
  auto fix = [&](TextureRef &ref) {
    if (ref.empty()) return;
    auto it = tex_map.find(ref.path);
    if (it == tex_map.end()) it = tex_map.find(resolve_asset_path(ref.path));
    ref.path = it != tex_map.end() ? it->second : make_asset_relative(ref.path);
  };
  size_t missing = 0;
  for (auto &m : r.materials) {
    if (!m) continue;
    for (TextureRef *ref : import_texture_refs(*m)) {
      if (!ref->empty() && !fs::exists(resolve_asset_path(ref->path)) && !fs::exists(ref->path)) missing++;
      fix(*ref);
    }
  }
  const auto *source_paths = files.source_material_paths.empty() ? nullptr : &files.source_material_paths;
  const size_t made = import_material_assets(r, model, rewrite_materials, source_paths);
  std::vector<GameObject *> objects;
  GameObject *root = instantiate_import(*scene_, r, fs::stem(path), nullptr, &objects);
  if (root) {
    root->set_world_position(cam_.pivot);
    select(root->id);
  }
  import_outlines(objects, outline, outline_width);  // (the preview's Outline switch, task 0152)
  /* Its animations as clips (task 0139), the first playing on the root. The tracks name the nodes; the objects made
   * may differ (an armature renamed for uniqueness): each path is rewritten onto its object. */
  std::vector<std::string> clip_paths;
  std::unordered_map<std::string, int> node_of_path;
  for (size_t i = 0; i < r.nodes.size(); i++) node_of_path.emplace(import_node_path(r, (int)i), (int)i);
  for (size_t i = 0; root && i < r.clips.size(); i++) {
    AnimationClip clip = r.clips[i];
    for (AnimTrack &t : clip.tracks) {
      const auto it = node_of_path.find(t.path);
      if (it != node_of_path.end() && objects[(size_t)it->second]) t.path = anim_path(*root, *objects[(size_t)it->second]);
      else if (it != node_of_path.end()) t.keys.clear();  // (a folded end bone's track: nothing to move)
    }
    /* Tracks with no keys dropped: the folded nodes' (cleared above) and any a reader left empty. */
    clip.tracks.erase(std::remove_if(clip.tracks.begin(), clip.tracks.end(), [](const AnimTrack &t) { return t.keys.empty(); }), clip.tracks.end());
    const std::string rel = save_imported_clip(*root, clip, model, i == 0);
    if (!rel.empty()) clip_paths.push_back(rel);
    else Log::warn("Import: the clip '%s' couldn't be written under Assets/Animations/%s", clip.name.c_str(), model.c_str());
  }
  if (before_commit) before_commit(root);
  mark_changed("Import " + fs::filename(path));
  project_listed_ = -100;
  image_assets_time_ = -100;
  invalidate_material_textures();
  Log::info("Imported %s: %s in %.0f ms", fs::filename(path).c_str(), r.summary.c_str(), t.ms());
  if (made) Log::info("Materials: %zu in Assets/Materials/%s (an edited one is kept when the model is imported again)", made, model.c_str());
  for (const std::string &c : clip_paths) Log::info("Clip: %s%s", c.c_str(), c == clip_paths.front() ? " (playing on the root: Window > Animation)" : "");
  for (const std::string &n : r.notes) Log::info("Import: %s", n.c_str());
  if (missing) Log::warn("%zu texture reference(s) could not be found next to the model", missing);
}

/* The character a motion goes onto: the one the selection is in (its topmost object), else the scene's only one. */
GameObject *Editor::motion_target() {
  auto has_rig = [](GameObject &top) {
    bool found = false;
    std::function<void(GameObject &)> walk = [&](GameObject &g) {
      found = found || g.get<Armature>() || g.get<Bone>();
      for (GameObject *c : g.children)
        if (!found) walk(*c);
    };
    walk(top);
    return found;
  };
  GameObject *top = active_object();
  while (top && top->parent) top = top->parent;
  if (top && has_rig(*top)) return top;
  GameObject *only = nullptr;
  int count = 0;
  for (GameObject *g : scene_->roots)
    if (has_rig(*g)) only = g, count++;
  return count == 1 ? only : nullptr;
}

/* ---------------------------------------------------------------- the import preview (task 0152) */

const std::vector<std::string> &import_shading_names() {
  static const std::vector<std::string> names = [] {
    std::vector<std::string> n = {"As Imported", "PBR"};
    for (const std::string &style : toon_style_names()) n.push_back(style);
    return n;
  }();
  return names;
}
int import_shading_index(const std::string &word) {
  std::string w = to_lower(word);
  w.erase(std::remove(w.begin(), w.end(), ' '), w.end());
  if (w == "asis" || w == "asimported" || w == "file") return 0;
  if (w == "pbr") return 1;
  if (w == "soft") return 2 + toon_style_index("Soft Anime");  // (the short forms the console help lists)
  if (w == "gg" || w == "guilty") return 2 + toon_style_index("Guilty Gear");
  const int style = toon_style_index(word);
  return style >= 0 ? 2 + style : -1;
}

/* The file's materials under a shading: each starts again from the text the file gave (so a style picked earlier is
 * undone), then PBR's model or a toon style's preset over it - the maps stay the file's (an MToon shade map stays
 * under Soft Anime). The preview scene and the import share these materials. */
void Editor::apply_import_shading(std::vector<MaterialPtr> &mats, const std::vector<std::string> &originals, int shading) {
  for (size_t i = 0; i < mats.size() && i < originals.size(); i++) {
    const MaterialPtr &m = mats[i];
    if (!m || originals[i].empty()) continue;
    load_material_text(originals[i], *m);
    if (shading == 1) m->shading_model = 0;
    else if (shading >= 2) apply_toon_style(*m, shading - 2);
    m->touch();
  }
}

/* Every mesh node gets a material of its own in `r` (the instantiation would make one outside the list, which no
 * shading could reach); true when any node has a mesh at all. */
static bool import_meshes_with_materials(ImportResult &r) {
  bool any = false;
  for (ImportedNode &n : r.nodes) {
    if (!n.mesh) continue;
    any = true;
    if (!n.materials.empty()) continue;
    MaterialPtr m = make_material(n.name, Vec3(0.8f));
    n.materials.push_back(m);
    r.materials.push_back(m);
  }
  return any;
}

bool Editor::begin_import_preview(const std::string &path, bool copy_into_assets) {
  if (ipv_.open) {  // one at a time: this one waits for Import or Cancel
    ipv_queue_.push_back({path, copy_into_assets});
    Log::info("Import: %s waits for the preview of %s", fs::filename(path).c_str(), fs::filename(ipv_.path).c_str());
    return true;
  }
  if (jobs_async()) return import_job_start(path, copy_into_assets, true, -1);  // (round 413: read on a worker; the dialog opens when it lands)
  ImportResult r;
  if (!import_model(path, r)) {
    Log::error("Import failed (%s): %s", fs::filename(path).c_str(), r.error.c_str());
    return true;
  }
  return begin_import_preview_with(path, copy_into_assets, r);
}

/* The preview from a model read: false when there is nothing to look at (a motion-only file) - the plain import then. */
bool Editor::begin_import_preview_with(const std::string &path, bool copy_into_assets, ImportResult &r) {
  if (!import_meshes_with_materials(r)) return false;  // nothing to look at (a motion-only file): the plain import
  ipv_ = ImportPreview();
  ImportPreview &pv = ipv_;
  pv.open = true;
  pv.path = path;
  pv.copy_into_assets = copy_into_assets;
  pv.result = std::move(r);
  for (const MaterialPtr &m : pv.result.materials) pv.originals.push_back(m ? save_material_text(*m) : std::string());
  pv.scene = std::make_unique<Scene>();
  instantiate_import(*pv.scene, pv.result, fs::stem(path), nullptr, nullptr);
  /* The file's own outlines (an MMD model's) as the switch's starting state. */
  pv.scene->for_each([&](GameObject &g) {
    if (const Outline *ol = g.get<Outline>()) pv.outline = true, pv.outline_width = ol->thickness;
  });
  pv.shading = std::max(0, std::min((int)import_shading_names().size() - 1, import_shading_pref_));
  if (pv.shading != 0) apply_import_shading(pv.result.materials, pv.originals, pv.shading);
  pv.last_time = now_seconds();
  dialog_ = Dialog::ImportPreview;
  return true;
}

void Editor::import_preview_outline(bool on, float width) {
  ImportPreview &pv = ipv_;
  pv.outline = on;
  pv.outline_touched = true;
  pv.outline_width = finite_bits(width) ? std::max(0.0005f, std::min(1.0f, width)) : 0.01f;
  pv.version++;
  if (!pv.scene) return;
  pv.scene->for_each([&](GameObject &g) {
    if (!g.get<MeshRenderer>()) return;
    Outline *ol = g.get<Outline>();
    if (!on) {
      if (ol) g.remove_component(ol);
      return;
    }
    if (!ol) ol = g.add<Outline>();
    ol->thickness = pv.outline_width;
    ol->world_space = true;
  });
}

/* The preview's picture: the model on a turntable, lit from the preview's own camera, drawn by the CPU rasterizer
 * (every material, painted maps included) into its own image; drawn again only when something it shows changed
 * (the turn in 2-degree steps, so a spin isn't a render every frame). */
void Editor::render_import_preview(int w, int h) {
  ImportPreview &pv = ipv_;
  if (!pv.scene || w < 8 || h < 8) return;
  ImportPreview::Key key;
  key.yaw_q = (int)std::lround(pv.yaw / 2.0f);
  key.w = w, key.h = h, key.shading = pv.shading, key.version = pv.version, key.outline = pv.outline;
  key.width_q = (int)std::lround(pv.outline_width * 1000.0f);
  if (key == pv.key && ipv_img_.width == w && ipv_img_.height == h) return;
  pv.key = key;
  AABB b;
  pv.scene->for_each([&](GameObject &g) {
    if (g.get<MeshRenderer>()) b.add(g.world_bounds());
  });
  if (!b.valid()) b.add(Vec3(-0.5f)), b.add(Vec3(0.5f));
  const Vec3 c = b.center();
  const float rad = std::max(0.05f, length(b.extent()));
  const Quat q = Quat::euler(Vec3(15.0f, (float)(key.yaw_q * 2), 0.0f));
  const Vec3 eye = c - q.rotate(Vec3(0, 0, 1)) * (rad * 2.4f);
  const Mat4 v = Mat4::look_at(eye, c, Vec3(0, 1, 0)), p = Mat4::perspective(40.0f * kDeg2Rad, w / (float)h, rad * 0.05f, rad * 10.0f);
  ipv_img_.resize(w, h);
  ipv_rt_.attach(ipv_img_, {0, 0, w, h});
  /* The headlight from the preview's camera, a little above and to its right, so the turn never shows a back-lit side;
   * plain tone mapping (the scene's view transform and exposure are the scene's, not the file's). */
  LightingEnv env = make_lighting(eye, false, true);
  if (!env.lights.empty()) env.lights[0].direction = normalize(q.rotate(Vec3(0.2f, -0.3f, 1.0f)));
  env.view_transform = ViewTransform::Standard;
  env.exposure = 0.0f;
  std::vector<DrawItem> items;
  pv.scene->for_each([&](GameObject &g) {
    const MeshRenderer *mr = g.get<MeshRenderer>();
    const MeshFilter *mf = g.get<MeshFilter>();
    if (!g.active_in_hierarchy() || !mr || !mr->enabled || !mf || !mf->mesh) return;
    const Mesh *m = g.evaluated_mesh(1);
    if (!m) return;
    items.push_back(mesh_draw_item(g, *m, *mr, true, false));
    DrawItem o;
    if (outline_draw_item(g, *m, items.back(), 1, 1.0f, o)) items.push_back(o);
  });
  RasterOptions opt;  // (the defaults, not the Scene view's debug and overlay options)
  opt.shade = ShadeMode::Deferred;
  ipv_r3d_.begin(&ipv_rt_, v, p, env, opt);
  ipv_r3d_.clear_sky((p * v).inverse(), {0.33f, 0.47f, 0.68f}, {0.70f, 0.74f, 0.79f}, {0.27f, 0.26f, 0.25f});
  for (const DrawItem &it : items) ipv_r3d_.add(it);
  ipv_r3d_.flush();
}

void Editor::finish_import_preview(bool do_import) {
  ImportPreview &pv = ipv_;
  if (!pv.open) return;
  if (do_import) {
    ScopedTimer t;
    const ImportOutline outline = !pv.outline_touched ? ImportOutline::Keep : pv.outline ? ImportOutline::Set : ImportOutline::Off;
    finish_import(pv.path, pv.copy_into_assets, pv.result, t, outline, pv.outline_width, pv.shading != 0);
  }
  else Log::info("Import of %s cancelled: nothing was written", fs::filename(pv.path).c_str());
  ipv_ = ImportPreview();
  ipv_img_ = Image();
  if (dialog_ == Dialog::ImportPreview) dialog_ = Dialog::None;
  if (ipv_queue_.empty()) return;
  const std::pair<std::string, bool> next = ipv_queue_.front();  // the next dropped file's turn
  ipv_queue_.erase(ipv_queue_.begin());
  import_model_file(next.first, next.second);
}

void Editor::draw_import_preview_dialog(const std::function<void()> &close) {
  auto &u = ui_;
  ImportPreview &pv = ipv_;
  if (!pv.open) {
    close();
    return;
  }
  {
    Recti r = u.popup_row(u.row_h() + u.px(6));
    u.label({r.x + u.px(10), r.y, r.w, r.h}, "Import " + fs::filename(pv.path), u.theme.text_bright);
    u.tooltip(pv.path);
    u.canvas.hline(r.x, r.right(), r.bottom() - 1, u.theme.separator);
  }
  draw_ipv_picture();
  auto line = [&](const std::string &text, uint32_t color) {
    const Recti r = u.popup_row();
    u.label({r.x + u.px(10), r.y, r.w - u.px(20), r.h}, text, color);
  };
  const std::string destination = "Add to " + scene_->name + "  /  " + assets_dir_;
  line(destination, u.theme.text_dim);
  u.tooltip(destination + "\nModel copies go in Meshes, maps in Textures, materials in Materials and clips in Animations."
                          "\nReimport can update companion files. Cancel leaves the scene and files unchanged.");
  line(pv.result.summary, u.theme.text);
  for (size_t i = 0; i < pv.result.notes.size() && i < 5; i++) line(pv.result.notes[i], u.theme.text_dim);
  if (pv.result.notes.size() > 5) {  // (task 0271: all of them here, on request - not only in the Console after the import)
    if (ipv_all_notes_)
      for (size_t i = 5; i < pv.result.notes.size() && i < 40; i++) line(pv.result.notes[i], u.theme.text_dim);
    const Recti r = u.popup_row();
    if (!ipv_all_notes_) u.label({r.x + u.px(10), r.y, r.w - u.px(130), r.h}, strprintf("... and %zu more notes", pv.result.notes.size() - 5), u.theme.text_dim);
    const Recti nb{r.right() - u.px(116), r.y + u.px(1), u.px(106), r.h - u.px(2)};
    if (u.record_buttons) u.button_rects["import:All Notes"] = nb;
    if (u.button(nb, ipv_all_notes_ ? "Fewer Notes" : "All Notes")) ipv_all_notes_ = !ipv_all_notes_;
  }
  draw_ipv_shading_row();
  draw_ipv_outline_row();
  const Recti b = u.popup_row(u.row_h() + u.px(10));
  const Recti ok{b.right() - u.px(180), b.y + u.px(4), u.px(80), b.h - u.px(8)}, cancel{b.right() - u.px(92), b.y + u.px(4), u.px(80), b.h - u.px(8)};
  if (u.record_buttons) u.button_rects["ipv:Import"] = ok, u.button_rects["ipv:Cancel"] = cancel;
  if (u.button(ok, "Import")) {  // (task 0253: the import runs two frames on, "Importing ..." in the tray meanwhile)
    busy("Importing " + fs::filename(ipv_.path), [this] { finish_import_preview(true); });
    close();
    return;
  }
  if (u.button(cancel, "Cancel")) {
    finish_import_preview(false);
    close();
  }
}

/* The picture: turning on its own (30 degrees a second, by the clock) until dragged, then where the drag left it. */
void Editor::draw_ipv_picture() {
  auto &u = ui_;
  ImportPreview &pv = ipv_;
  const int ph = std::min(u.px(300), fb_.height / 3);  // (a short window keeps the buttons below in reach)
  Recti row = u.popup_row(ph + u.px(8));
  const Recti pic{row.x + u.px(10), row.y + u.px(4), row.w - u.px(20), ph};
  if (u.hovered(pic) && u.in.down[0]) {
    if (pv.dragging) pv.yaw += (u.in.mx - pv.drag_x) * 0.5f;
    pv.dragging = true;
    pv.turning = false;
  }
  else pv.dragging = false;
  pv.drag_x = u.in.mx;
  const double now = now_seconds();
  if (pv.turning) pv.yaw += (float)std::min(0.25, std::max(0.0, now - pv.last_time)) * 30.0f;
  pv.last_time = now;
  pv.yaw = std::fmod(pv.yaw + 360.0f, 360.0f);
  render_import_preview(pic.w, pic.h);
  if (ipv_img_.width == pic.w && ipv_img_.height == pic.h) {  // (a picture of another size: nothing drawn this frame)
    Image *fb = u.canvas.target();
    const Recti dst = pic.intersect(u.canvas.clip());
    for (int y = dst.y; y < dst.bottom(); y++) std::memcpy(fb->row(y) + dst.x, ipv_img_.row(y - pic.y) + (dst.x - pic.x), sizeof(uint32_t) * (size_t)std::max(0, dst.w));
  }
  u.tooltip("Drag to turn the model.");
  if (pv.turning) u.redraw = true;
}

/* The shading: every material of the preview under one of them. */
void Editor::draw_ipv_shading_row() {
  auto &u = ui_;
  ImportPreview &pv = ipv_;
  const Recti r = u.popup_row(u.row_h() + u.px(6));
  u.label({r.x + u.px(10), r.y, u.px(70), r.h}, "Shading");
  const std::vector<std::string> &names = import_shading_names();
  int x = r.x + u.px(80);
  for (size_t i = 0; i < names.size(); i++) {
    const int bw = u.font.text_width(names[i]) + u.px(14);
    const Recti br{x, r.y + u.px(2), bw, r.h - u.px(4)};
    if (u.record_buttons) u.button_rects["ipv:" + names[i]] = br;
    if (u.button(br, names[i], pv.shading == (int)i) && pv.shading != (int)i) {
      pv.shading = (int)i;
      apply_import_shading(pv.result.materials, pv.originals, (int)i);
      pv.version++;
    }
    x += bw + u.px(4);
  }
  u.tooltip("How every material of the model is shaded: as the file made it, PBR, or a toon style over the file's\n"
            "materials (their maps stay). The .mat files are written with this (existing ones too, unless As Imported);\n"
            "the Materials window edits them after.");
}

void Editor::draw_ipv_outline_row() {
  auto &u = ui_;
  ImportPreview &pv = ipv_;
  const Recti r = u.popup_row(u.row_h() + u.px(6));
  bool on = pv.outline;
  const Recti cb{r.x + u.px(10), r.y + u.px(2), r.h - u.px(4), r.h - u.px(4)};
  if (u.record_buttons) u.button_rects["ipv:Outline"] = cb;
  const bool toggled = u.checkbox(cb, on);
  u.label({cb.right() + u.px(6), r.y, u.px(70), r.h}, "Outline");
  float width = pv.outline_width;
  const bool changed = u.float_field(u.id("ipv_outline_width"), {r.x + u.px(110), r.y + u.px(2), u.px(90), r.h - u.px(4)}, width, 0.001f, 0.0005f, 1.0f, "%.3f m");
  if (toggled || changed) import_preview_outline(on, width);
  u.tooltip("A toon outline (the inverted hull) on every mesh, this thick in metres. Untouched, a file's own outlines (an\n"
            "MMD model's) come in as they are.");
}

/* A motion file (task 0137: MMD's .vmd) onto a character: Assets/Animations/<character>/<motion>.anim, played by the
 * character's Animation component (Unity's way), shown in the Animation window. */
void Editor::import_motion_file(const std::string &path) {
  if (playing_) return refuse("Import Motion: stop Play first", "stop", "Stop Play");
  GameObject *root = motion_target();
  if (!root) return Log::warn("Import %s: select the character it moves (an object with bones)", fs::filename(path).c_str());
  AnimationClip clip;
  std::vector<std::string> notes;
  std::string error;
  if (!import_vmd_file(path, *root, clip, notes, error)) return Log::error("Import failed (%s): %s", fs::filename(path).c_str(), error.c_str());
  const std::string rel = save_imported_clip(*root, clip, root->name, true);
  if (rel.empty()) return Log::warn("Import Motion: couldn't write the clip for %s", fs::filename(path).c_str());
  const std::string copy = fs::join(fs::parent(resolve_asset_path(rel)), fs::filename(path));  // (the motion kept beside its clip, as models are)
  if (fs::normalize(copy) != fs::normalize(path)) fs::copy_file(path, copy);
  mark_changed("Import Motion");
  Log::info("Imported %s onto '%s': %s", fs::filename(path).c_str(), root->name.c_str(), rel.c_str());
  for (const std::string &n : notes) Log::info("Import: %s", n.c_str());
}

std::string Editor::save_imported_clip(GameObject &root, const AnimationClip &clip, const std::string &folder, bool play) {
  const std::string dir = "Assets/Animations/" + clip_file_name(folder), base = clip_file_name(clip.name);
  std::string rel = dir + "/" + base + ".anim";
  for (int k = 2; fs::exists(resolve_asset_path(rel)); k++) rel = dir + "/" + base + " " + std::to_string(k) + ".anim";
  fs::make_dirs(fs::parent(resolve_asset_path(rel)));
  AnimationClipPtr c = create_clip_asset(rel, clip.name);
  if (!c) return "";
  const std::string asset_path = c->asset_path;
  *c = clip;
  c->asset_path = asset_path;
  c->touch();
  save_dirty_clip_assets();
  anim_clip_paths_listed_ = -100;
  invalidate_project_listing();
  if (!play) return rel;
  Animation *an = root.get<Animation>();
  if (!an) an = root.add<Animation>();
  an->clip = rel;
  anim_.root = root.id;
  return rel;
}

/* Round 407 (task 0384): a .anim file - Unity's AnimationClip YAML or Blendity's own clip text - copied into
 * Assets/Animations and opened in the Animation window on the selected object (the clip's paths are Unity's child paths,
 * which Blendity's tracks use too). What the file holds that Blendity can't carry is said. */
bool Editor::import_unity_anim(const std::string &path_in) {
  const std::string src = resolve_asset_path(path_in);  // (an absolute path stays as it is)
  std::string text;
  if (!fs::read_file(src, text)) return Log::warn("import: can't read %s", src.c_str()), false;
  AnimationClip probe;
  std::vector<std::string> notes;
  std::string why;
  const bool unity = is_unity_anim_text(text);
  bool lossy = false;
  if (unity ? !unity_anim_to_clip(text, probe, &notes, &why, &lossy) : !load_clip_text(text, probe)) return Log::warn("import: %s is not an animation clip%s%s", src.c_str(), why.empty() ? "" : ": ", why.c_str()), false;
  std::string rel = make_asset_relative(src);
  const bool inside = rel.rfind("Assets/", 0) == 0;
  if (!inside) {  // (a file from elsewhere: a copy in the project, Unity's text kept as it is)
    rel = "Assets/Animations/" + fs::stem(src) + ".anim";
    for (int k = 2; fs::exists(resolve_asset_path(rel)); k++) rel = strprintf("Assets/Animations/%s %d.anim", fs::stem(src).c_str(), k);
    fs::make_dirs(fs::parent(resolve_asset_path(rel)));
    if (!fs::write_file(resolve_asset_path(rel), text)) return Log::warn("import: can't write %s", rel.c_str()), false;
  }
  const AnimationClipPtr clip = clip_asset(rel);
  if (!clip) return Log::warn("import: %s didn't load as a clip", rel.c_str()), false;
  GameObject *root = active_object();
  if (root) anim_pick_clip(root, rel);
  for (const std::string &n : notes) Log::warn("import %s: %s", fs::filename(rel).c_str(), n.c_str());
  if (unity) Log::info("%s stays Unity's file%s: edits save to %s beside it; export anim writes a Unity file", fs::filename(rel).c_str(), lossy ? " (it holds more than the clip)" : "", fs::filename(unity_clip_sibling(rel)).c_str());
  Log::info("%s: %s with %zu track(s) at %g fps%s%s", unity ? "Unity clip" : "Clip", fs::filename(rel).c_str(), clip->tracks.size(), clip->frame_rate, root ? " - in the Animation window on " : "", root ? root->name.c_str() : "");
  project_listed_ = -100;  // (the Project panel lists again)
  return true;
}

/* Round 407 (review): after a save moved a Unity clip's edits to its Blendity copy, the Animation components that name
 * the Unity file name the copy - in the scene text too, so a saved scene opens with the edits. */
void Editor::repoint_moved_clips() {
  bool any = false;
  scene_->for_each([&](GameObject &g) {
    Animation *a = g.get<Animation>();
    if (!a || a->clip.empty()) return;
    const std::string to = clip_redirect(a->clip);
    if (to == a->clip || !clip_asset(to)) return;
    a->clip = to, any = true;
  });
  if (!any) return;
  scene_dirty_ = true;
  stable_ = scene_->clone();  // (the step just committed holds the new paths too)
}

/* Round 407: export anim <out.anim> [clip] - the open clip (or the one named) as a Unity AnimationClip file. */
bool Editor::export_unity_anim(const std::string &out_in, const std::string &clip_path) {
  const AnimationClipPtr clip = clip_path.empty() ? anim_clip() : clip_asset(clip_path);
  if (!clip) return Log::warn("export anim: no clip - open one in the Animation window or name its path"), false;
  std::string out = resolve_asset_path(out_in);
  if (fs::extension(out) != ".anim") out += ".anim";
  fs::make_dirs(fs::parent(out));
  std::vector<std::string> notes;
  if (!fs::write_file(out, clip_to_unity_anim(*clip, anim_root(), &notes))) return Log::warn("export anim: can't write %s", out.c_str()), false;
  for (const std::string &n : notes) Log::warn("export anim: %s", n.c_str());
  Log::info("Unity clip written: %s (%zu track(s); drop it into a Unity project's Assets - a .meta is made on import)", out.c_str(), clip->tracks.size());
  return true;
}

/* shape list | add <name> [amount] | set <name> <weight> | remove <name> | rename | duplicate | mix | edit | filter (task 0135,
 * round 406): the selected object's shape keys.
 * add makes a key pushing every vertex out along its normal by `amount` (0.1 m): an inflate morph to animate. */
void Editor::shape_command(const std::vector<std::string> &t) {
  GameObject *g = active_object();
  MeshFilter *mf = g ? g->mesh_filter() : nullptr;
  if (!mf || !mf->mesh) return Log::warn("shape: select an object with a mesh");
  const std::string sub = t.size() > 1 ? to_lower(t[1]) : "list";
  if (sub != "list" && blockout_refuses_edit_mode(g)) return;  // (round 477: keys on a Blockout's mesh would go at the next rebuild)
  MeshRenderer *mr = g->get<MeshRenderer>();
  if (sub == "list") {
    if (mf->mesh->shape_keys.empty()) return Log::info("%s has no shape keys (shape add <name>)", g->name.c_str());
    for (const ShapeKey &k : mf->mesh->shape_keys)
      Log::info("  %-24s %.3f%s", k.name.c_str(), mr ? mr->shape_weight(k.name) : 0.0f, k.delta.size() == mf->mesh->vert_count() ? "" : " (the mesh was edited since: off)");
    return;
  }
  if (sub == "mix") {  // (round 406: Blender's New Shape from Mix - the weighted deltas as one key)
    fold_edit_shape_of(*g);  // (an open edit counts as its key)
    Mesh &m = *mesh_make_mutable(mf->mesh);
    std::string nm = t.size() > 2 ? t[2] : "Mix";
    for (int k = 2; m.find_shape(nm) >= 0; k++) nm = strprintf("%s %d", t.size() > 2 ? t[2].c_str() : "Mix", k);
    ShapeKey k{nm, std::vector<Vec3>(m.vert_count(), Vec3(0.0f))};
    for (const ShapeKey &s : m.shape_keys) {
      const float w = mr ? mr->shape_weight(s.name) : 0.0f;
      if (w == 0.0f || s.delta.size() != k.delta.size()) continue;
      for (size_t i = 0; i < k.delta.size(); i++) k.delta[i] = k.delta[i] + s.delta[i] * w;
    }
    m.shape_keys.push_back(std::move(k));
    m.touch();
    if (!mr) g->add<MeshRenderer>();
    mark_changed("New Shape from Mix");
    return Log::info("Shape key '%s': the mix of the weights as one shape", nm.c_str());
  }
  if (sub == "filter") {  // (round 406: the foldout's filter box, for scripts and tests)
    blend_shape_filter_ = t.size() > 2 ? t[2] : "";
    return;
  }
  if (t.size() < 3) return Log::warn("shape list | add <name> [amount] | set <name> <weight> | remove <name> | rename <name> <new> | duplicate <name> [new] | mix [name] | edit <name>|off | filter [text]");
  const std::string name = t[2];
  if (sub == "edit") {  // (round 406: Edit this shape)
    set_edit_shape(*g, to_lower(name) == "off" ? std::string() : name);
    return;
  }
  if (sub == "rename") {  // (round 406: the key, the weights, the clips' tracks and the visemes follow)
    if (t.size() < 4) return Log::warn("shape rename <name> <new>");
    Mesh &m = *mesh_make_mutable(mf->mesh);
    const int i = m.find_shape(name);
    if (i < 0) return Log::warn("shape: no key '%s'", name.c_str());
    if (m.find_shape(t[3]) >= 0) return Log::warn("shape: '%s' is there already", t[3].c_str());
    m.shape_keys[(size_t)i].name = t[3];
    if (m.edit_shape == name) m.edit_shape = t[3];
    if (mr) {
      const float w = mr->shape_weight(name);
      mr->shape_weights.erase(std::remove_if(mr->shape_weights.begin(), mr->shape_weights.end(), [&](const auto &p) { return p.first == name; }), mr->shape_weights.end());
      if (w != 0.0f) mr->set_shape_weight(t[3], w);
      if (mr->edit_shape == name) mr->edit_shape = t[3];
    }
    const std::string old_prop = "MeshRenderer.BlendShape/" + name, new_prop = "MeshRenderer.BlendShape/" + t[3];
    if (anim_clip())  // (the open clip's tracks, inside the undo step)
      anim_edit_keys("Rename Shape Key", [&](AnimationClip &c) {
        for (AnimTrack &tr : c.tracks)
          if (tr.property == old_prop) tr.property = new_prop;
      });
    scene_->for_each([&](GameObject &o) {  // (the avatar's visemes and jaw shapes that name the shape on this mesh)
      AvatarDescriptorComponent *d = o.get<AvatarDescriptorComponent>();
      if (!d || (!d->viseme_mesh.empty() && d->viseme_mesh != g->name)) return;
      for (std::string &v : d->visemes) v = v == name ? t[3] : v;
      if (d->mouth_open_shape == name) d->mouth_open_shape = t[3];
      if (d->jaw_flap_shape == name) d->jaw_flap_shape = t[3];
    });
    m.touch();
    return mark_changed("Rename Shape Key");
  }
  if (sub == "duplicate") {  // (round 406)
    fold_edit_shape_of(*g);  // (the copy takes the edit so far)
    Mesh &m = *mesh_make_mutable(mf->mesh);
    const int i = m.find_shape(name);
    if (i < 0) return Log::warn("shape: no key '%s'", name.c_str());
    std::string nm = t.size() > 3 ? t[3] : name + " Copy";
    for (int k = 2; m.find_shape(nm) >= 0; k++) nm = strprintf("%s %d", t.size() > 3 ? t[3].c_str() : (name + " Copy").c_str(), k);
    ShapeKey k{nm, m.shape_keys[(size_t)i].delta};
    m.shape_keys.push_back(std::move(k));
    m.touch();
    return mark_changed("Duplicate Shape Key");
  }
  if (sub == "set") {
    if (!mr) mr = g->add<MeshRenderer>();
    mr->set_shape_weight(name, t.size() > 3 ? (float)std::atof(t[3].c_str()) : 1.0f);
    return mark_changed("Shape Key Weight");
  }
  if (sub == "remove" && mr && mr->edit_shape == name) fold_edit_shape_of(*g);  // (round 406: the basis back before the key goes)
  Mesh &m = *mesh_make_mutable(mf->mesh);
  if (sub == "remove") {
    const int i = m.find_shape(name);
    if (i < 0) return Log::warn("shape: no key '%s'", name.c_str());
    m.shape_keys.erase(m.shape_keys.begin() + i);
    m.touch();
    return mark_changed("Remove Shape Key");
  }
  if (sub != "add") return Log::warn("shape list | add <name> [amount] | set <name> <weight> | remove <name> | rename <name> <new> | duplicate <name> [new] | mix [name] | edit <name>|off | filter [text]");
  if (m.find_shape(name) >= 0) return Log::warn("shape: '%s' is there already", name.c_str());
  const float amount = t.size() > 3 ? (float)std::atof(t[3].c_str()) : 0.1f;
  const std::vector<Vec3> n = meshops::vertex_normals(m);
  ShapeKey k{name, std::vector<Vec3>(m.vert_count(), Vec3(0.0f))};
  for (size_t i = 0; i < k.delta.size() && i < n.size(); i++) k.delta[i] = n[i] * amount;
  m.shape_keys.push_back(std::move(k));
  m.touch();
  if (!mr) g->add<MeshRenderer>();
  mark_changed("Add Shape Key");
  Log::info("Shape key '%s' on %s: its weight in the Inspector (MeshRenderer > BlendShapes), animatable as MeshRenderer.BlendShape/%s", name.c_str(), g->name.c_str(), name.c_str());
}

/* A file in the project's Assets already. */
bool Editor::inside_assets(const std::string &path) const {
  const std::string a = to_lower(fs::normalize(assets_dir_)), p = to_lower(fs::normalize(path));
  return p.size() > a.size() && p.compare(0, a.size(), a) == 0 && (p[a.size()] == '/' || p[a.size()] == '\\');
}

/* The model file into Assets/Meshes, with its .mtl (OBJ) or .bin (glTF) beside it; where it went. A different model
 * of the same name there already (every Sketchfab download is scene.gltf) puts this one in a folder of its own,
 * Meshes/<name> 2/, so the file still finds its .bin by the name it gives it. */
std::string Editor::copy_model_into_assets(const std::string &path) {
  std::string mesh_dir = fs::join(assets_dir_, "Meshes");
  std::string dst = fs::join(mesh_dir, fs::filename(path));
  for (int k = 2; fs::exists(dst) && fs::normalize(dst) != fs::normalize(path) && !same_file_content(dst, path); k++) {
    mesh_dir = fs::join(fs::join(assets_dir_, "Meshes"), fs::stem(path) + " " + std::to_string(k));
    dst = fs::join(mesh_dir, fs::filename(path));
  }
  fs::make_dirs(mesh_dir);
  if (fs::normalize(dst) != fs::normalize(path)) fs::copy_file(path, dst);
  const std::string ext = fs::extension(path);
  if (ext != ".obj" && ext != ".gltf") return dst;
  const std::string side = fs::join(fs::parent(path), fs::stem(path) + (ext == ".obj" ? ".mtl" : ".bin"));
  if (fs::exists(side)) fs::copy_file(side, fs::join(mesh_dir, fs::filename(side)));
  return dst;
}

/* The folder name under Assets/Materials and Assets/Textures for a model's import: its name, or "<name> 2"... when
 * that folder came from another model of the same name. Each folder lists the files it was imported from
 * (.import-source), so importing the same model again reuses its folder - and the .mat files edited since. */
std::string Editor::import_folder(const std::vector<std::string> &sources, const std::string &stem) {
  const std::string base = safe_file_name(stem);
  std::string name = base;
  for (int k = 2; k < 1000; k++) {
    const std::string dir = fs::join(fs::join(assets_dir_, "Materials"), name);
    if (!fs::exists(dir) || import_folder_matches(dir, sources)) break;
    name = base + " " + std::to_string(k);
  }
  const std::string dir = fs::join(fs::join(assets_dir_, "Materials"), name), marker = fs::join(dir, ".import-source");
  std::string text;
  fs::read_file(marker, text);
  for (const std::string &s : sources)
    if (!import_folder_matches(dir, {s})) text += to_lower(fs::normalize(s)) + "\n";
  fs::make_dirs(dir);
  fs::write_file(marker, text);
  return name;
}

bool Editor::import_folder_matches(const std::string &dir, const std::vector<std::string> &sources) const {
  std::string text;
  if (!fs::read_file(fs::join(dir, ".import-source"), text)) return false;
  for (const std::string &s : sources)
    if (("\n" + text).find("\n" + to_lower(fs::normalize(s)) + "\n") != std::string::npos) return true;
  return false;
}

/* Whether this model was imported before (its folder is there): its textures are kept as they are then. */
bool Editor::import_folder_reused(const std::vector<std::string> &sources, const std::string &stem) const {
  const std::string base = safe_file_name(stem);
  for (int k = 1; k < 1000; k++) {
    const std::string dir = fs::join(fs::join(assets_dir_, "Materials"), k == 1 ? base : base + " " + std::to_string(k));
    if (!fs::exists(dir)) return false;
    if (import_folder_matches(dir, sources)) return true;
  }
  return false;
}

/* Textures outside the project into Assets/Textures/<folder>/: two of one name get two files ("body 2.png"); a texture
 * from an earlier import of this model is kept (it may have been edited, as the .mat files are). */
void Editor::copy_import_textures(const std::vector<std::string> &textures, const std::string &folder, bool again,
                                  std::unordered_map<std::string, std::string> &tex_map) {
  const std::string tex_dir = fs::join(fs::join(assets_dir_, "Textures"), folder);
  std::vector<std::string> taken;
  for (const std::string &tp : textures) {
    if (!fs::exists(tp) || tex_map.count(tp) || inside_assets(tp)) continue;
    fs::make_dirs(tex_dir);
    const std::string same = fs::join(tex_dir, fs::filename(tp));
    const bool keep = again && fs::exists(same) && std::find(taken.begin(), taken.end(), same) == taken.end();
    const std::string td = keep || (fs::exists(same) && same_file_content(same, tp)) ? same : free_name(tex_dir, fs::filename(tp), taken);
    if (td != same || !fs::exists(td)) fs::copy_file(tp, td);
    taken.push_back(td);
    tex_map[tp] = make_asset_relative(td);
  }
}

/* Unity's Extract Materials, on import (task 0134): every material of the model as Assets/Materials/<model>/<name>.mat,
 * the model's renderers using those assets. A .mat already there (an earlier import, maybe edited since) is used as it
 * is, never overwritten. The count made or reused. */
size_t Editor::import_material_assets(ImportResult &r, const std::string &model, bool rewrite,
                                       const std::map<const Material *, std::string> *source_paths) {
  std::unordered_map<const Material *, MaterialPtr> asset_of;
  std::unordered_set<std::string> names;
  for (const MaterialPtr &m : r.materials) {
    if (!m || asset_of.count(m.get())) continue;
    std::string rel;
    if (source_paths) {
      const auto path = source_paths->find(m.get());
      if (path == source_paths->end()) continue;
      rel = path->second;
    }
    else rel = import_material_path(*m, model, names);
    MaterialPtr a = fs::exists(resolve_asset_path(rel)) ? material_asset(rel) : nullptr;
    if (a && rewrite) {
      /* A look chosen at import (task 0152) lands in the existing file too; As Imported keeps what was edited. */
      load_material_text(save_material_text(*m), *a);
      a->touch();
    }
    if (!a && !source_paths) {
      if (fs::exists(resolve_asset_path(rel))) {
        Log::warn("Import kept the material local because the existing asset could not be read: %s", rel.c_str());
        continue;
      }
      fs::make_dirs(fs::parent(resolve_asset_path(rel)));
      a = create_material_asset(*m, rel);
    }
    if (a) asset_of[m.get()] = a;
  }
  auto swap = [&](MaterialPtr &m) {
    const auto it = m ? asset_of.find(m.get()) : asset_of.end();
    if (it != asset_of.end()) m = it->second;
  };
  for (ImportedNode &n : r.nodes)
    for (MaterialPtr &m : n.materials) swap(m);
  for (MaterialPtr &m : r.materials) swap(m);
  return asset_of.size();
}

void Editor::assign_texture_to_selection(const std::string &asset_path) {
  /* A procedural texture (round 337): its outputs, as the Textures window's Assign (read as a picture it was "unsupported TGA"). */
  if (fs::extension(asset_path) == ".ptex") return assign_texture_asset_to_selection(asset_path);
  int n = 0;
  for (GameObject *g : selected_objects(false)) {
    auto *mr = g->get<MeshRenderer>();
    if (!mr) continue;
    /* Unity: dropping a texture on an object creates a material for it. */
    std::string mname = starts_with(asset_path, "generated:") ? asset_path.substr(10) : fs::stem(asset_path);
    if (mr->materials.empty() || !mr->materials[0]) mr->materials = {make_material(mname, Vec3(1.0f))};
    Material &m = *mr->materials[0];
    m.base_map = TextureRef{asset_path, false};
    m.base_color = Vec3(1.0f);
    m.procedural = 0;
    m.touch();
    n++;
  }
  if (n) {
    invalidate_material_textures();
    mark_changed("Assign Texture");
    Log::info("Assigned %s as Base Map on %d object(s)", asset_path.c_str(), n);
  }
}

void Editor::assign_material_to_faces(int slot) {
  GameObject *g = edit_object();
  if (!g) return;
  Mesh &m = *mesh_make_mutable(*edit_mesh_ptr());
  if (m.face_material.empty()) m.face_material.assign(m.face_count(), 0);
  m.sync_attributes();
  int n = 0;
  for (size_t f = 0; f < m.face_count() && f < face_sel_.size(); f++)
    if (face_sel_[f]) {
      m.face_material[f] = slot;
      n++;
    }
  if (!n) {
    Log::warn("Select faces first (press 3 for face mode)");
    return;
  }
  auto *mr = g->get<MeshRenderer>();
  if (mr) {
    /* Grow the Materials array so the slot exists (new slots get a fresh material). */
    static const Vec3 palette[] = {{0.8f, 0.8f, 0.8f}, {0.85f, 0.35f, 0.25f}, {0.3f, 0.6f, 0.9f}, {0.4f, 0.75f, 0.35f}, {0.9f, 0.75f, 0.3f}};
    while ((int)mr->materials.size() <= slot) {
      size_t i = mr->materials.size();
      mr->materials.push_back(make_material(strprintf("Material.%03zu", i), palette[i % 5]));
    }
  }
  m.touch();
  mark_changed("Assign Material");
  Log::info("Assigned material slot %d to %d face(s)", slot, n);
}

}  // namespace bl
