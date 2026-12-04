// SPDX-License-Identifier: GPL-2.0-or-later
// Import a Unity prefab or scene (round 370, task 0347): a .prefab or .unity file from an unpacked package (or a Unity
// project's Assets copied in) made into objects under one root - its meshes found by GUID through the packages'
// .unity-guids and the .meta files, a model's submesh by the fileID its .meta names; nested prefabs, lights,
// cameras, colliders; scripts and the rest kept as Engine Components. One Undo step.
#include "editor.h"

#include "../scene/import.h"
#include "../scene/material.h"
#include "../scene/unity_material.h"
#include "../scene/unity_scene.h"
#include "../render/unity_lightmaps.h"
#include "../core/core.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <set>
#ifndef _WIN32
#include <sys/stat.h>
#endif

namespace bl {

namespace {

using GuidIndex = UnityGuidIndex;

/* A package folder's .unity-guids lines, with the .meta texts kept in its .unity-meta folder. */
void read_package_guids(const std::string &dir, const std::string &project_root, GuidIndex &out) {
  std::string text;
  if (!fs::read_file(fs::join(dir, ".unity-guids"), text)) return;
  for (size_t at = 0; at < text.size();) {
    size_t end = text.find('\n', at);
    if (end == std::string::npos) end = text.size();
    const std::string line = text.substr(at, end - at);
    at = end + 1;
    const size_t t1 = line.find('\t'), t2 = t1 == std::string::npos ? t1 : line.find('\t', t1 + 1);
    if (t2 == std::string::npos) continue;
    UnityGuidEntry &e = out[line.substr(0, t1)];
    e = UnityGuidEntry{};  // (round 485: a GUID two packages share is the later one's file - with no mean measured on the other's)
    e.path = fs::join(project_root, line.substr(t2 + 1));
    e.table = dir;  // (round 485: where this package's `.unity-stats` is, for a mean measured later)
    fs::read_file(fs::join(fs::join(dir, ".unity-meta"), line.substr(0, t1) + ".meta"), e.meta);
  }
  unity_stats_read(dir, out);  // (round 485, ADR 0131: the means of the textures its materials read their gloss from)
}

}  // namespace

/* Every GUID the project knows: the unpacked packages' and any .meta file beside an asset (a Unity project's Assets
 * copied in). */
GuidIndex unity_guid_index(const std::string &assets_dir, const std::string &project_root) {
  GuidIndex out;
  std::function<void(const std::string &, int)> walk = [&](const std::string &dir, int depth) {
    if (depth > 16) return;
    read_package_guids(dir, project_root, out);
    for (const DirEntry &de : fs::list(dir)) {
      const std::string p = fs::join(dir, de.name);
      if (de.is_dir) {
        walk(p, depth + 1);
        continue;
      }
      if (fs::extension(de.name) != ".meta") continue;
      std::string meta;
      fs::read_file(p, meta);
      const std::string guid = meta_guid(meta);
      if (!guid.empty() && !out.count(guid)) out[guid] = {p.substr(0, p.size() - 5), meta};
    }
  };
  walk(assets_dir, 0);
  return out;
}

namespace {

struct KeptGuidIndex {
  std::shared_ptr<const UnityGuidIndex> index;
  std::string root;
  double at = -1e9;
  uint64_t signature = 0;
  bool signed_ = false;  // (the signature is of the state this index was walked from)
  /* Round 511: the files the index reads that were written just before it was signed, by path and a hash of their contents
   * (see assets_signature). */
  std::vector<std::pair<std::string, uint64_t>> racy;
};
KeptGuidIndex &kept_guid_index() {
  static KeptGuidIndex kept;
  return kept;
}

/* Round 507: a fingerprint of everything unity_guid_index reads - every entry under Assets, the hidden .unity-guids / .unity-stats /
 * .unity-meta ones too, by name, size and write time (a sum of per-entry hashes: the walk's order doesn't matter). Listing the folders
 * costs a few ms where reading each .meta costs seconds in a project of tens of thousands of files; any difference rebuilds the index.
 * On Windows a file replaced by one of the same size with the same write time (a copy or an unpack that keeps archive times) is not
 * seen; POSIX's change time catches that when the replacement lands in a later second.
 *
 * Round 511, git's "racy" rule: a write time can't tell two edits apart inside one tick of the file clock - CI's quick Windows runner
 * wrote a .meta, read the index, rewrote it with another GUID of the same size and read again inside one tick, and the stale index
 * answered. So when `racy` is given, the files the index reads (.meta, .unity-guids, .unity-stats) written within kRacySeconds of now
 * are listed with a hash of their contents; unity_guid_index_checked keeps them with the index and reuses it only while each still
 * hashes the same. The signature itself stays free of contents and of the clock, so an untouched Assets matches itself however
 * long ago it was written. A racy file that can't be read, or more than kRacyBytes of them (a package unpacked a moment ago, write
 * times in the future), makes the state unkeepable (`keepable` false: the next import walks again). A clock skewed by more than
 * the window between the editor and a network drive is not covered. */
constexpr int kRacySeconds = 3;
constexpr uint64_t kRacyBytes = 32ull << 20;
namespace sfs = std::filesystem;

struct FileStamp {
  uint64_t size = 0, changed = 0;
  sfs::file_time_type written;
  bool failed = false;
};

FileStamp file_stamp(const sfs::directory_entry &entry) {
  std::error_code size_err, write_err;
  FileStamp stamp;
  stamp.size = (uint64_t)entry.file_size(size_err);
  stamp.written = entry.last_write_time(write_err);
  stamp.failed = size_err || write_err;
#ifndef _WIN32
  struct stat st;
  if (::stat(entry.path().c_str(), &st) == 0) stamp.changed = (uint64_t)st.st_ctime;
  else stamp.failed = true;
#endif
  return stamp;
}

struct RecentScan {
  struct Hint {
    std::string path;
    FileStamp stamp;
  };
  std::vector<Hint> files;
  size_t path_bytes = 0;
  bool complete = true;

  void add(std::string path, const FileStamp &stamp) {
    // Bound staging independently of the hash budget, including empty files and long paths.
    constexpr size_t max_paths = 16384, max_path_bytes = 1u << 20;
    if (files.size() == max_paths || path.size() > max_path_bytes - path_bytes) {
      complete = false;
      return;
    }
    path_bytes += path.size();
    files.push_back({std::move(path), stamp});
  }
};

using RecentHashes = std::vector<std::pair<std::string, uint64_t>>;

sfs::file_time_type recent_cutoff() {
  return sfs::file_time_type::clock::now() - std::chrono::seconds(kRacySeconds);
}

bool index_reads(const std::string &name) {
  return fs::extension(name) == ".meta" || name == ".unity-guids" || name == ".unity-stats";
}

uint64_t content_hash(const std::string &path, bool &ok) {
  std::string bytes;
  ok = fs::read_file(path, bytes);
  uint64_t h = 1469598103934665603ull;
  for (char c : bytes) h = (h ^ (unsigned char)c) * 1099511628211ull;
  return h;
}

uint64_t assets_signature(const std::string &assets_dir, bool &keepable,
                          sfs::file_time_type racy_after, RecentHashes *racy = nullptr, RecentScan *hints = nullptr) {
  uint64_t sum = 0, racy_bytes = 0;
  std::error_code ec;
  keepable = true;
  // A directory we cannot enumerate cannot certify the kept index.
  sfs::recursive_directory_iterator it(sfs::u8path(assets_dir), ec), end;
  for (; !ec && it != end; it.increment(ec)) {
    if (it.depth() > 16) {
      it.disable_recursion_pending();
      continue;
    }
    std::error_code e2;
    std::string name = it->path().generic_u8string();
    uint64_t h = 1469598103934665603ull;
    for (char c : name) h = (h ^ (unsigned char)c) * 1099511628211ull;
    const bool directory = it->is_directory(e2);
    if (e2) keepable = false;
    if (!directory) {  // (a folder by its name only: NTFS updates a folder's time in its parent's listing late, so it differs from one walk to the next)
      const FileStamp stamp = file_stamp(*it);
      const uint64_t when = (uint64_t)stamp.written.time_since_epoch().count();
      for (uint64_t v : {stamp.size, when, stamp.changed}) h = (h ^ v) * 1099511628211ull, h ^= h >> 29;
      const bool recent = (racy || (hints && hints->complete)) && !stamp.failed && stamp.written >= racy_after;
      if ((stamp.failed || recent) && index_reads(it->path().filename().u8string())) {
        // Only regular files are eligible for content reads. A FIFO named x.meta has no readable size here.
        const bool regular = it->is_regular_file(e2);
        if (e2 || (regular && stamp.failed)) keepable = false;
        if (regular && recent && racy) {
          bool ok = racy_bytes <= kRacyBytes && stamp.size <= kRacyBytes - racy_bytes;
          if (ok) {
            racy_bytes += stamp.size;
            const std::string path = it->path().u8string();
            racy->push_back({path, content_hash(path, ok)});
          }
          else racy_bytes = kRacyBytes + 1;
          if (!ok) keepable = false;
        }
        else if (regular && recent && hints) hints->add(std::move(name), stamp);
      }
    }
    sum += h;
  }
  if (ec) keepable = false;
  return sum;
}

bool hash_recent_hints(const RecentScan &hints, RecentHashes &racy) {
  if (!hints.complete) return false;
  uint64_t bytes = 0;
  for (const auto &hint : hints.files) {
    std::error_code ec;
    const sfs::directory_entry entry(sfs::u8path(hint.path), ec);
    if (ec || !entry.is_regular_file(ec) || ec) return false;
    const FileStamp current = file_stamp(entry);
    if (current.failed || current.size != hint.stamp.size || current.written != hint.stamp.written ||
        current.changed != hint.stamp.changed || current.size > kRacyBytes - bytes) return false;
    bytes += current.size;
    bool ok = false;
    const uint64_t hash = content_hash(hint.path, ok);
    if (!ok) return false;
    racy.push_back({hint.path, hash});
  }
  return true;
}

}  // namespace

std::shared_ptr<const UnityGuidIndex> unity_guid_index_cached(const std::string &assets_dir, const std::string &project_root, bool fresh) {
  KeptGuidIndex &k = kept_guid_index();
  if (!fresh && k.index && k.root == assets_dir && now_seconds() - k.at < 5.0) return k.index;
  k.index = std::make_shared<const UnityGuidIndex>(unity_guid_index(assets_dir, project_root));
  k.root = assets_dir, k.at = now_seconds(), k.signed_ = false, k.racy.clear();
  return k.index;
}

std::shared_ptr<const UnityGuidIndex> unity_guid_index_checked(const std::string &assets_dir, const std::string &project_root, bool *reused) {
  KeptGuidIndex &k = kept_guid_index();
  // A cache hit only uses the previous recent files. Check them after the metadata scan, including
  // files that have aged past the recent window. A hash taken during the scan could miss a later edit.
  bool same = false;
  bool metadata_miss = false;
  uint64_t sig = 0;
  RecentScan hints;
  const auto cutoff = recent_cutoff();
  const bool check_kept = k.index && k.signed_ && k.root == assets_dir;
  if (check_kept) {
    bool scanned;
    sig = assets_signature(assets_dir, scanned, cutoff, nullptr, &hints);
    same = scanned && k.signature == sig;
    metadata_miss = scanned && !same;
  }
  for (const auto &r : k.racy) {  // (round 511: the files written just before the index was signed must still hold what it read)
    if (!same) break;
    bool ok = false;
    same = content_hash(r.first, ok) == r.second && ok;
  }
  if (reused) *reused = same;
  if (same) return k.at = now_seconds(), k.index;

  // A definite metadata miss can sign the first enumeration, as the released scan did,
  // after rechecking the recorded recent files. A late hash miss still takes a fresh signature.
  // All paths use the initial age boundary, even when a recent file ages out before hashing.
  RecentHashes racy;
  const bool clock_reversed = check_kept && recent_cutoff() < cutoff;
  bool keepable = !clock_reversed && metadata_miss && hash_recent_hints(hints, racy);
  if (!keepable) {
    racy.clear();
    sig = assets_signature(assets_dir, keepable, cutoff, &racy);
  }
  k.index = std::make_shared<const UnityGuidIndex>(unity_guid_index(assets_dir, project_root));
  k.root = assets_dir, k.at = now_seconds(), k.signature = sig, k.signed_ = keepable && !clock_reversed, k.racy = std::move(racy);
  return k.index;
}

std::string unity_shader_name(const UnityGuidIndex &index, const std::string &guid, int64_t file_id) {
  if (guid == "0000000000000000f000000000000000") return file_id == 45 ? "Standard (Specular setup)" : file_id == 46 ? "Standard" : "Unlit";
  if (guid == "933532a4fcc9baf4fa0491de14d08ed7") return "Lit";      // (URP's Lit)
  if (guid == "8d2bb70cbf9db8d4da26e15b26e74248") return "SimpleLit";
  if (guid == "650dd9526735d5b46b79224bc6e94025") return "Unlit";    // (URP's Unlit)
  const auto it = index.find(guid);
  if (it == index.end()) return std::string();
  /* The name the shader declares (Shader "Hidden/lilToonOutline"): its file's name is often a code ("lts_o"). */
  std::string head;
  fs::read_prefix(it->second.path, 4096, head);
  const size_t at = head.find("Shader \""), end = at == std::string::npos ? at : head.find('"', at + 8);
  return end == std::string::npos ? fs::stem(it->second.path) : head.substr(at + 8, end - at - 8);
}

/* Round 401: a scene's global PostProcessVolume (PPv2) - its profile onto the camera that carries the PostProcessLayer
 * (else the Main Camera): the tonemapper and exposure as the scene's, bloom, grading and vignette as the camera's filter
 * effects, so the Game view, F12 and the Scene view (which looks through the active camera's filters) show it. */
void Editor::apply_unity_post_processing(const std::vector<UnityDoc> &docs, UnityImport &ctx) {
  const UnityDoc *volume = nullptr, *layer = nullptr;
  for (const UnityDoc &d : docs) {
    if (d.class_id != 114) continue;
    if (d.body.get("sharedProfile") && d.body.get("isGlobal") && d.body.num("isGlobal", 0.0) != 0.0 && d.body.file_id("sharedProfile")) volume = volume ? volume : &d;  // (the first global one - review 401)
    if (d.body.get("volumeTrigger") && d.body.get("volumeLayer")) layer = layer ? layer : &d;
  }
  if (!volume) return;
  const std::string rel = ctx.path_of ? ctx.path_of(volume->body.guid("sharedProfile")) : std::string();
  std::string text;
  if (rel.empty() || !fs::read_file(resolve_asset_path(rel), text)) return ctx.notes.push_back("the post-processing profile isn't in the project: the look stays Blendity's");
  UnityPostProfile profile;
  if (!unity_post_profile(text, profile)) return ctx.notes.push_back("the post-processing profile couldn't be read: the look stays Blendity's");
  GameObject *cam = nullptr;
  const std::string layer_object = layer ? std::to_string(layer->body.file_id("m_GameObject")) : std::string();  // (the layer sits on the camera it draws for - review 401)
  scene_->for_each([&](GameObject &g) {
    const UnityOrigin *o = cam || layer_object.empty() ? nullptr : g.get<UnityOrigin>();
    if (o && o->game_object == layer_object && g.camera()) cam = &g;
  });
  if (!cam) main_camera(*scene_, &cam);
  if (!cam) return ctx.notes.push_back("the post-processing profile has no camera to go on");
  unity_post_apply(profile, *scene_, *cam, ctx.notes);
  Log::info("Import Unity: the post-processing profile's look is on %s (%s%s%s)", cam->name.c_str(), profile.grading.on ? "grading" : "", profile.bloom.on ? " bloom" : "",
            profile.vignette.on ? " vignette" : "");
}

/* Round 401: the scene's skybox material by GUID, read as the shader reads it. */
bool load_unity_skybox(const std::string &guid, UnitySkybox &out) {
  const std::string assets = resolve_asset_path("Assets");
  const std::shared_ptr<const UnityGuidIndex> index = unity_guid_index_cached(assets, fs::parent(assets));
  const auto it = index->find(guid);
  std::string text;
  if (it == index->end() || !fs::read_file(it->second.path, text)) return false;
  return unity_skybox(text, [&](const std::string &g) {
        const auto t = index->find(g);
        return t == index->end() ? std::string() : make_asset_relative(t->second.path);
      }, [&](const std::string &g, int64_t fid) { return unity_shader_name(*index, g, fid); }, out);
}

/* Round 421 (ADR 0113): the scene's lightmap settings (its LightingSettings asset through the project's GUIDs, else its
 * own) as Generate Lighting's; what Blendity doesn't bake yet said. Unity's numbers kept as they are: a bake here then
 * spends what Unity's spends, so the two are compared at the same settings. */
void Editor::apply_unity_bake_settings(const std::vector<UnityDoc> &docs, std::vector<std::string> &notes) {
  std::string asset_text, missing_guid;
  for (const UnityDoc &d : docs) {
    if (d.class_id != 157) continue;
    const std::string guid = d.body.guid("m_LightingSettings");
    if (guid.empty()) continue;
    const std::string assets = resolve_asset_path("Assets");
    const std::shared_ptr<const UnityGuidIndex> index = unity_guid_index_cached(assets, fs::parent(assets));
    const auto it = index->find(guid);
    if (it == index->end() || !fs::read_file(it->second.path, asset_text)) missing_guid = guid;
  }
  UnityBakeSettings u;
  if (!unity_bake_settings(docs, asset_text, u)) return;
  LightingSettings &l = scene_->lighting;  // (unity_bake_settings clamped every number to the window's ranges)
  l.texels_per_unit = u.texels;
  l.max_size = u.max_size;
  l.padding = u.padding;
  l.direct_samples = u.direct;
  l.indirect_samples = u.indirect;
  l.bounces = u.bounces;
  l.denoise = u.filtering != 0;
  l.baked_gi = u.baked_gi;
  l.directional_mode = u.directional;  // (round 426)
  l.lighting_mode = u.mixed == 1 ? 2 : u.mixed == 2 ? 1 : 0;  // (round 444: Unity's m_MixedBakeMode - 1 Subtractive, 2 Shadowmask)
  /* Round 454 (ADR 0118): Shadowmask Mode and Shadow Distance are QualitySettings in Unity, not the scene's: the project's
   * ProjectSettings when it is here, else Unity's defaults (Distance Shadowmask, 150 m). The editor script's file, read
   * later, replaces them with the running project's. */
  l.shadowmask_mode = 1, l.shadow_distance = 150.0f;
  const std::string quality = scene_->unity.file.empty() ? std::string() : unity_find_quality_settings(resolve_asset_path(scene_->unity.file));
  int q_mode = 0;
  float q_distance = 0.0f;
  if (!quality.empty() && unity_quality_shadowmask(quality, q_mode, q_distance)) l.shadowmask_mode = q_mode, l.shadow_distance = std::max(0.1f, q_distance);
  l.bake_device = u.backend == 2 ? 2 : 0;  // (round 430: Unity's Progressive GPU on the card; its CPU or Enlighten as the Render device - never slower than before, review 430)
  scene_->unity_bake = u;
  if (!missing_guid.empty())
    notes.push_back("the scene's Lighting Settings asset (" + missing_guid + ") isn't in this project: " + u.source + " used for the bake");
  std::string missing;
  auto add = [&](const std::string &s) { missing += (missing.empty() ? "" : ", ") + s; };
  if (u.backend == 0) add("Enlighten's bake (its settings read as the Progressive Lightmapper's)");
  if (u.ao) add("ambient occlusion");
  if (u.filtering == 1) add("Unity's automatic denoiser (Blendity's filter instead)");
  if (u.filtering == 2 && u.denoiser_indirect != 0)
    add(u.denoiser_indirect == 1 ? "the OptiX denoiser (Blendity's filter instead)" : "Unity's denoiser (Blendity's filter instead)");
  /* The settings are information (the log); only what isn't baked yet is a note (a warning). */
  Log::info("Import Unity: the lightmap settings came from %s: %.0f texels per unit, %d direct and %d indirect samples, %d bounces%s", u.source.c_str(),
            u.texels, u.direct, u.indirect, u.bounces, u.baked_gi ? "" : "; Baked Global Illumination off");
  if (!missing.empty()) notes.push_back("not baked yet from the scene's lightmap settings: " + missing);
}

std::map<std::string, std::map<std::string, float>> &unity_gloss_wanted() {
  static std::map<std::string, std::map<std::string, float>> wanted;
  return wanted;
}

std::map<std::string, UnityGlossMean> &unity_gloss_session_means() {
  static std::map<std::string, UnityGlossMean> means;
  return means;
}

const float *unity_gloss_session_mean(const std::string &guid, const std::string &path) {
  const auto it = unity_gloss_session_means().find(guid);
  if (it == unity_gloss_session_means().end() || it->second.path != path || it->second.bytes != unity_file_bytes(path)) return nullptr;
  return it->second.mean.data();
}

bool unity_material_text(const std::string &text) { return text.find("--- !u!21 ") != std::string::npos; }

static bool read_unity_material(const std::string &text, const std::string &path, Material &m, UnityMaterialInfo &info) {
  if (!unity_material_text(text)) return false;  // (a Material document: anything else isn't one - no index walked for it)
  const std::string assets = resolve_asset_path("Assets");
  const std::shared_ptr<const UnityGuidIndex> index = unity_guid_index_cached(assets, fs::parent(assets));
  const bool ok = unity_material(text, [&](const std::string &guid) {
        const auto it = index->find(guid);
        return it == index->end() ? std::string() : make_asset_relative(it->second.path);
      }, [&](const std::string &guid, int64_t fid) { return unity_shader_name(*index, guid, fid); }, m, info,
      [&](const std::string &guid) {  // (round 400: the shader's own properties - a .shader in the project)
        const auto it = index->find(guid);
        std::string source;
        if (it == index->end() || fs::extension(it->second.path) != ".shader" || !fs::read_file(it->second.path, source)) return std::vector<std::string>();
        return unity_shader_properties(source);
      },
      [&](const std::string &guid, float &alpha) -> bool {  // (round 485, ADR 0131: the mean of the alpha Unity's shader samples)
        const auto it = index->find(guid);
        if (it == index->end()) return false;
        const float *mean = it->second.has_mean ? it->second.mean : unity_gloss_session_mean(guid, it->second.path);
        if (!mean) return false;
        alpha = unity_sampled_alpha(it->second.meta, mean);
        return true;
      });
  if (!ok) return false;
  /* Its gloss is in a texture no table has measured yet (a package unpacked before round 485, or a Unity project's
   * Assets copied in): the gloss job measures it off the frame and reads this material again - this one, by its path,
   * not every Unity material of the project. */
  const auto gloss = info.gloss_pending ? index->find(info.gloss_texture) : index->end();
  if (gloss != index->end() && image_extension_supported(fs::extension(gloss->second.path))) unity_gloss_wanted()[info.gloss_texture][path] = m.roughness;
  m.import_outline = info.outline_width, m.import_outline_color = info.outline_color;
  for (const std::string &n : info.notes) Log::info("Unity material %s: %s", path.c_str(), n.c_str());
  if (!info.known) Log::warn("Unity material %s: its shader (%s) isn't one Blendity reads - its main texture and colour came in", path.c_str(), info.shader.c_str());
  return true;
}

bool load_unity_material(const std::string &text, const std::string &path, Material &m) {
  UnityMaterialInfo info;
  return read_unity_material(text, path, m, info);
}

bool measured_unity_roughness(const std::string &path, const std::map<std::string, float> &requests, float &provisional, float &measured) {
  std::string text;
  Material fresh;
  UnityMaterialInfo info;
  if (!fs::read_file(resolve_asset_path(path), text) || !read_unity_material(text, path, fresh, info) || info.gloss_pending) return false;
  const auto request = requests.find(info.gloss_texture);
  if (request == requests.end()) return false;
  provisional = request->second;  // The value shown when this material asked, even if its source scale has since changed.
  measured = fresh.roughness;
  return provisional != measured;
}

namespace {

/* The mesh name a model's .meta gives a fileID (Unity 2019+: internalIDToNameTable; before: fileIDToRecycleName). */
std::string meta_mesh_name(const YamlNode &root, int64_t file_id) {
  const YamlNode *importer = nullptr;  // (ModelImporter, or any importer that names its sub-assets)
  for (const auto &[key, v] : root.map) importer = key.find("Importer") != std::string::npos ? &v : importer;
  if (!importer) return "";
  const std::string fid = std::to_string(file_id);
  if (const YamlNode *recycle = importer->get("fileIDToRecycleName"))
    for (const auto &[k, name] : recycle->map)
      if (k == fid) return name.value;
  const YamlNode *table = importer->get("internalIDToNameTable");
  for (const YamlNode &e : table ? table->seq : std::vector<YamlNode>()) {
    const YamlNode *first = e.get("first");
    bool match = false;
    for (const auto &[cls, id] : first ? first->map : std::vector<std::pair<std::string, YamlNode>>()) match = match || id.value == fid;
    if (match) return e.str("second");
  }
  return "";
}

/* Every .unity-model-ids table in the project's Assets (round 395: Unity's numbers for models' parts), by GUID. */
std::map<std::string, UnityModelIds> read_model_id_tables(const std::string &path) {
  std::map<std::string, UnityModelIds> out;
  std::string text;
  if (fs::read_file(path, text)) parse_unity_model_ids(text, out);
  return out;
}

/* What one import reads once (review 370: a prefab used a hundred times was read a hundred times). */
struct ImportCache {
  std::map<std::string, ImportResult> models;          // (by path)
  std::map<std::string, YamlNode> metas;               // (by GUID: a model's .meta, parsed)
  std::map<std::string, std::vector<UnityDoc>> prefabs; // (by GUID; empty: not one)
  std::map<std::string, MaterialPtr> materials;         // (round 507: by GUID, null: not a .mat in the project)
  int first_mesh_fallbacks = 0;
  double model_ms = 0.0, material_ms = 0.0;  // (round 507: the time of the model reads and of the material lookups, for the parts table)
};

const ImportResult &model_of(ImportCache &c, const std::string &path) {
  auto m = c.models.find(path);
  if (m != c.models.end()) return m->second;
  m = c.models.emplace(path, ImportResult{}).first;
  const double t0 = now_seconds();
  if (!import_model(path, m->second)) Log::warn("Import Unity: %s - %s", fs::filename(path).c_str(), m->second.error.c_str());
  unity_drop_unused_materials(m->second);  // (round 399: as Unity's submeshes - only the materials in use)
  c.model_ms += (now_seconds() - t0) * 1000.0;
  return m->second;
}

/* A model's part for a MeshFilter: the one whose mesh Unity numbers with the fileID (round 395: its name hashed, a
 * name's second mesh "...1"), else the one its .meta names, else the node or mesh named as the object (Unity names a
 * model's objects after its nodes), else the first - counted. */
const ImportedNode *pick_part(const ImportResult &r, int64_t fid, const std::string &name, const std::string &object, int &fallbacks) {
  const ImportedNode *first = nullptr, *by_meta = nullptr, *by_object = nullptr;
  std::map<std::string, int> seen;
  for (const ImportedNode &n : r.nodes) {
    if (!n.mesh) continue;
    const std::string &mesh_name = n.mesh->name.empty() ? n.name : n.mesh->name;
    if (unity_hashed_file_id("Mesh", mesh_name, seen[mesh_name]++) == fid || unity_hashed_file_id("Mesh", n.name) == fid) return &n;
    first = first ? first : &n;
    by_meta = by_meta ? by_meta : !name.empty() && (n.mesh->name == name || n.name == name) ? &n : nullptr;
    by_object = by_object ? by_object : n.name == object || n.mesh->name == object ? &n : nullptr;
  }
  if (by_meta || by_object) return by_meta ? by_meta : by_object;
  fallbacks += first != nullptr;
  return first;
}

MeshPtr builtin_mesh(int64_t file_id) {
  const char *kind = unity_builtin_mesh(file_id);
  if (!kind) return nullptr;
  const std::string k = kind;
  if (k == "Cube") return primitives::cube();
  if (k == "Sphere") return primitives::uv_sphere();
  if (k == "Cylinder") return primitives::cylinder();
  if (k == "Capsule") return primitives::capsule();
  if (k == "Plane") return primitives::plane();
  return primitives::quad();
}

}  // namespace

/* A Unity file's path as typed: as it is, else under the project's folder or Assets (round 395: the console's
 * `import Assets/Imported/.../Scene.unity` had read nothing). */
std::string Editor::unity_scene_path(const std::string &path) const {
  if (path.empty() || fs::exists(path)) return path;
  const std::string in_project = fs::join(project_root_, path);
  return fs::exists(in_project) ? in_project : resolve_asset_path(path);
}

/* import <file>.prefab|.unity: its objects under one root named for the file, selected; one Undo step. As the scene
 * (round 395: a .unity opened): its objects at the top, its ambient and fog the scene's. */
bool Editor::import_unity_scene(const std::string &typed, bool as_scene, std::vector<UnityDoc> *read) {
  const std::string path = unity_scene_path(typed);
  unity_import_parts_.clear();
  double lap_at = now_seconds();
  auto lap = [&](const char *name) {  // (round 507: the parts table - each step's ms since the last lap)
    const double t = now_seconds();
    unity_import_parts_.push_back({name, (t - lap_at) * 1000.0});
    lap_at = t;
  };
  std::string text, why;
  std::vector<UnityDoc> docs;
  if (read) docs = std::move(*read);  // (re-check 395: an opened scene's documents, read once)
  if (!read && !fs::read_file(path, text)) return Log::warn("Import Unity %s: can't read %s", fs::extension(path).c_str(), path.c_str()), false;
  if (!read && !parse_unity_yaml(text, docs, why))
    return Log::warn("Import Unity %s: %s - %s", fs::extension(path).c_str(), fs::filename(path).c_str(), why.c_str()), false;
  lap("read + parse");
  const std::shared_ptr<const GuidIndex> kept = unity_guid_index_checked(assets_dir_, project_root_, &unity_import_index_reused_);  // (round 507: not walked again when Assets is as it was)
  const GuidIndex &index = *kept;
  lap("guid index");
  ImportCache cache;
  auto model_path = [&](const std::string &guid) {
    const auto it = index.find(guid);
    return it != index.end() && model_extension_supported(fs::extension(it->second.path)) ? it->second.path : std::string();
  };
  UnityImport ctx;
  ctx.source = make_asset_relative(path);  // (round 372: each object's UnityOrigin)
  std::replace(ctx.source.begin(), ctx.source.end(), '\\', '/');
  ctx.path_of = [&](const std::string &guid) {
    const auto it = index.find(guid);
    std::string p = it == index.end() ? std::string() : make_asset_relative(it->second.path);
    std::replace(p.begin(), p.end(), '\\', '/');
    return p;
  };
  ctx.mesh = [&](const std::string &guid, int64_t fid, const std::string &object, std::vector<MaterialPtr> &mats) -> MeshPtr {
    if (guid == kUnityBuiltinGuid) return builtin_mesh(fid);
    const std::string p = model_path(guid);
    if (p.empty()) return nullptr;
    auto meta = cache.metas.find(guid);
    if (meta == cache.metas.end()) meta = cache.metas.emplace(guid, parse_yaml(index.at(guid).meta)).first;
    const ImportedNode *pick = pick_part(model_of(cache, p), fid, meta_mesh_name(meta->second, fid), object, cache.first_mesh_fallbacks);
    if (pick) mats = pick->materials;
    std::map<std::string, MaterialPtr> converted;
    remap_unity_slots(mats, unity_material_remap(meta->second), ctx.material, converted);  // (round 399: the model's Materials tab, as Unity puts it)
    return pick ? pick->mesh : nullptr;
  };
  ctx.script_name = [&](const std::string &guid) {  // (a .cs file's class is its name; a DLL's many classes aren't)
    const auto it = index.find(guid);
    return it == index.end() || fs::extension(it->second.path) != ".cs" ? std::string() : fs::stem(it->second.path);
  };
  ctx.prefab = [&](const std::string &guid, std::vector<UnityDoc> &out) {
    auto c = cache.prefabs.find(guid);
    if (c == cache.prefabs.end()) {
      const auto it = index.find(guid);
      std::string t, w;
      std::vector<UnityDoc> docs;
      if (it != index.end() && fs::extension(it->second.path) == ".prefab" && fs::read_file(it->second.path, t)) parse_unity_yaml(t, docs, w);
      c = cache.prefabs.emplace(guid, std::move(docs)).first;
    }
    out = c->second;
    return !out.empty();
  };
  int volume_bakes = 0;
  std::vector<std::pair<GameObject *, LightVolumeSH>> unity_bakes;  // (round 398: Unity's Light Volume bakes, kept once the objects stand)
  ctx.light_volume_textures = [&](GameObject &g, const std::string &t0, const std::string &t1, const std::string &t2) {
    std::string text[3], why;
    const std::string *guids[3] = {&t0, &t1, &t2};
    for (int k = 0; k < 3; k++) {
      const auto it = index.find(*guids[k]);
      if (it == index.end() || !fs::read_file(it->second.path, text[k])) return;  // (not in the project: Unity keeps it)
    }
    LightVolumeSH sh;
    if (!light_volume_from_textures(text[0], text[1], text[2], sh, why)) return Log::warn("Import Unity: %s's Light Volume bake not read (%s)", g.name.c_str(), why.c_str());
    unity_bakes.push_back({&g, light_volume_from_unity(sh)});
  };
  ctx.material = [&](const std::string &guid) -> MaterialPtr {  // (round 371: a Unity .mat, converted as it loads)
    /* Round 507: once a GUID per import - a scene's ten thousand renderers wear a few hundred materials, and the library's lookup (path
     * normalised, redirects followed) cost 190 us a call: 1.9 s of a 2.4 s import. The library hands out one shared instance a path, so the
     * answer can't differ within the import. */
    const double t0 = now_seconds();
    auto kept = cache.materials.find(guid);
    if (kept == cache.materials.end()) {
      const auto it = index.find(guid);
      kept = cache.materials.emplace(guid, it == index.end() || fs::extension(it->second.path) != ".mat" ? nullptr : material_asset(make_asset_relative(it->second.path))).first;
    }
    cache.material_ms += (now_seconds() - t0) * 1000.0;
    return kept->second;
  };
  const std::map<std::string, UnityModelIds> tables = read_model_id_tables(unity_model_ids_path());
  ctx.model = [&](const std::string &guid, Scene &scene, UnityTargets &parts) -> GameObject * {
    const std::string p = model_path(guid);
    if (p.empty()) return nullptr;
    const ImportResult &r = model_of(cache, p);
    std::vector<GameObject *> made;
    GameObject *root = objects_from_model(r, fs::stem(p), scene, &made);
    auto meta = cache.metas.find(guid);
    if (meta == cache.metas.end()) meta = cache.metas.emplace(guid, parse_yaml(index.at(guid).meta)).first;
    ctx.materials += apply_unity_material_remap(made, unity_material_remap(meta->second), ctx.material);  // (round 399: Unity's Materials tab)
    UnityModelIds ids;
    unity_model_ids_from_meta(meta->second, ids);
    if (const auto t = tables.find(guid); t != tables.end()) ids.insert(t->second.begin(), t->second.end()), ctx.models_numbered->insert(guid);
    unity_model_targets(r, root, made, ids, parts);
    return unity_collapse_model_root(scene, root);  // (round 399: one top node is Unity's root itself)
  };
  lap("model id tables");
  commit_undo();
  lap("commit_undo");
  std::set<uint64_t> before;
  scene_->for_each([&](GameObject &g) { before.insert(g.id); });
  GameObject *root = scene_->create(fs::stem(path));
  if (!as_scene) root->set_world_position(cam_.pivot);
  lap("walk before");
  std::vector<std::pair<std::string, double>> passes;
  ctx.pass_ms = &passes;
  build_unity_objects(docs, *scene_, root, ctx);
  lap("build (all passes)");
  for (const auto &p : passes) unity_import_parts_.push_back({"  " + p.first, p.second});
  unity_import_parts_.push_back({"  (model reads, inside the passes)", cache.model_ms});
  unity_import_parts_.push_back({"  (material lookups, inside the passes)", cache.material_ms});
  lap_at = now_seconds();
  if (as_scene && unity_render_settings(docs, scene_->environment, ctx.notes, [&](const std::string &guid, UnitySkybox &sb) { return load_unity_skybox(guid, sb); }, &scene_->unity))
    Log::info("Import Unity: the scene's ambient, skybox and fog came in");
  if (as_scene) scene_->unity.file = make_asset_relative(path);  // (round 401: Export Unity Package writes the world, cameras and lights back into it)
  const int linear = as_scene ? unity_lights_linear_intensity(path) : -1;  // (round 459: the project's own setting)
  if (linear >= 0) {
    scene_->unity.lights_gamma = linear == 0;
    Log::info("Import Unity: the project's lights take their intensity %s (GraphicsSettings)", linear ? "linear" : "in gamma");
  }
  if (linear == -2)
    Log::info("Import Unity: the project's GraphicsSettings has no Lights Use Linear Intensity Blendity can read (binary?) - lights in gamma; `unity lightsgamma off` if it is on");
  if (as_scene) apply_unity_bake_settings(docs, ctx.notes);  // (round 421: Unity's lightmap settings as Generate Lighting's)
  if (as_scene) apply_unity_post_processing(docs, ctx);  // (round 401: the scene's global Post Processing volume as the Main Camera's look)
  int lightmapped = 0;
  for (const UnityDoc &d : docs) lightmapped += d.class_id == 157 && d.body.file_id("m_LightingDataAsset") != 0;
  if (ctx.probe_groups) ctx.notes.push_back(std::to_string(ctx.probe_groups) + " light probe group(s) came in as objects (Generate Lighting bakes at their probes; Unity's own bake comes with its lightmaps)");
  if (ctx.reflection_probes) ctx.notes.push_back(std::to_string(ctx.reflection_probes) + " reflection probe(s) came in (their bakes come with Unity's lightmaps, or Generate Lighting's)");  // (round 401)
  if (lightmapped && !fs::exists(path + ".unity-lighting"))  // (round 400: fetched once by Unity, shown after)
    ctx.notes.push_back("the scene's baked lightmaps are Unity's: Lighting > Use Unity's Lightmaps (or: unity lightmaps) has Unity read them - written back unchanged");
  lap("scene settings");
  std::vector<GameObject *> strays;  // (review 370: a variant's base, a parent loop - anything left at the top goes under the root)
  scene_->for_each([&](GameObject &g) {
    if (!g.parent && &g != root && !before.count(g.id)) strays.push_back(&g);
  });
  lap("walk strays");
  for (GameObject *g : strays) scene_->set_parent(g, root, -1, false);
  lap("set_parent strays");
  for (auto &[g, sh] : unity_bakes) light_volume_bakes_[g->id] = std::move(sh), volume_bakes++;  // (round 398: shown till Blendity bakes it)
  if (volume_bakes) livelink_light_volume_bakes_changed(), Log::info("Import Unity: %d Light Volume bake(s) read back from Unity", volume_bakes);
  if (ctx.objects == 0 && strays.empty() && root->children.empty()) {  // (nothing in it: no object, no Undo step)
    scene_->destroy(root);
    return Log::warn("Import Unity: %s has no objects", fs::filename(path).c_str()), false;
  }
  if (as_scene) {  // (a scene's objects at the top, as Unity's Hierarchy shows them)
    const std::vector<GameObject *> kids = root->children;
    for (GameObject *g : kids) scene_->set_parent(g, nullptr, -1, true);
    scene_->destroy(root), root = nullptr;
  }
  lap("unparent to top");
  if (root) expanded_.insert(root->id), select(root->id);
  mark_changed("Import " + fs::filename(path));
  lap("mark_changed");
  unity_ids_waiting_ = ctx.models_waiting;
  unity_ids_last_import_ = typed, unity_ids_last_opened_ = as_scene;
  if (lightmapped && fs::extension(path) == ".unity")  // (round 400: where Unity's lightmaps come from - a scene's, not a prefab's)
    unity_lighting_scene_ = path, unity_lighting_under_ = root ? root->id : 0;
  const std::string lighting_file = path + ".unity-lighting";
  if (lightmapped && as_scene && fs::exists(lighting_file)) apply_unity_lighting(lighting_file);  // (fetched before: shown at once)
  else if (lightmapped && !unity_editor_program().empty())
    toast(LogLevel::Info, "The scene's lightmaps are Unity's: Unity can read them for Blendity (a few minutes the first time)", "unity lightmaps", "Use Unity's Lightmaps");
  if (cache.first_mesh_fallbacks) ctx.notes.push_back(std::to_string(cache.first_mesh_fallbacks) + " mesh part(s) not named by their model's .meta or object: the model's first mesh used");
  if (ctx.dropped) ctx.notes.push_back(std::to_string(ctx.dropped) + " component(s) on objects that weren't found (a nested prefab not in the project) were left out");
  if (ctx.model_overrides_stale)  // (round 399: Unity shows them as unused overrides too)
    Log::info("Import Unity: %d override(s) name model parts Unity's own numbers don't have (the model changed since): kept for Unity, unused there too",
              ctx.model_overrides_stale);
  if (ctx.model_overrides_waiting) {  // (round 395: the parts' numbers are Unity's: asked of it once)
    const std::string what = strprintf("Import Unity: %d override(s) on %zu model(s)' parts (materials, shadows, parts turned off) wait for Unity's numbers for those parts",
                                       ctx.model_overrides_waiting, ctx.models_waiting.size());
    const char *again = as_scene ? "open the scene again" : "import it again";
    if (unity_editor_program().empty()) Log::warn("%s - install Unity (Unity Hub) and run: unity modelids, then %s", what.c_str(), again);
    else if (headless_) Log::info("%s: Unity numbers them now%s", what.c_str(), as_scene ? " (a script's open waits for it and opens the scene again)" : " (unity modelids wait, then import again)");
    else {  // (e2e 407: no button to press - Unity runs in the background and the scene opens again by itself)
      unity_ids_auto_reopen_ = as_scene, unity_ids_reopen_serial_ = undo_serial_ + 1;  // (+1: this import's own step is about to be pushed)
      toast(LogLevel::Info, what + ": Unity is numbering them in the background - the scene " + (as_scene ? "opens" : "imports") + " again by itself when it's done", "", "");
      read_unity_model_ids(false, false);
    }
  }
  if (ctx.materials || ctx.outlines || ctx.springs)
    Log::info("Import Unity: %d Unity material(s) converted, %d outline(s), %d PhysBone setting(s) kept as spring bones", ctx.materials, ctx.outlines, ctx.springs);
  for (const auto &[n, count] : count_notes(ctx.notes)) Log::warn("Import Unity: %s%s", n.c_str(), count > 1 ? strprintf(" (x%d)", count).c_str() : "");
  Log::info("Import Unity: %s - %d object(s), %d mesh(es)%s, %d light(s), %d camera(s), %d collider(s), %d nested prefab(s), %d engine "
            "component(s) kept as they are (scripts, VRChat's)%s", fs::filename(path).c_str(), ctx.objects, ctx.meshes,
            ctx.missing_meshes ? strprintf(" (%d not found)", ctx.missing_meshes).c_str() : "", ctx.lights, ctx.cameras, ctx.colliders, ctx.prefabs, ctx.engine,
            ctx.overrides_kept ? strprintf(", %d prefab override(s) applied, %d Blendity doesn't hold left to Unity", ctx.overrides_applied, ctx.overrides_kept).c_str()
                               : ctx.overrides_applied ? strprintf(", %d prefab override(s) applied", ctx.overrides_applied).c_str() : "");
  poll_unity_gloss();  // (round 485: its materials' gloss maps not measured yet go to the worker now - at once in a headless run)
  lap("notes, log, gloss poll");
  return true;
}

}  // namespace bl
