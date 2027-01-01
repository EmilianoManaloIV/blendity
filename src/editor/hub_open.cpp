// SPDX-License-Identifier: GPL-2.0-or-later
#include "hub_open.h"
#include "hub_recovery.h"
#include "history_session.h"
#include "../core/hub_projects.h"

#include "../core/hub_recovery.h"
#include "../core/hub_versions.h"
#include "../core/launch.h"
#include "../core/project_files.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string_view>

namespace bl::startup {
namespace {
namespace disk = std::filesystem;
using Path = disk::path;

Dispatch failure(const char *message) {
  return {{Action::Error, {}, {}}, Prompt::None, message};
}

bool compressed_header(std::string_view bytes, std::uintmax_t file_size) {
  // Zstandard frame header and first block (RFC 8878, sections 3.1.1.1 and 3.1.1.2).
  // Lite must recognize compressed scenes before it can hand them to a Full installation.
  if (bytes.size() < 5 || bytes.compare(0, 4, "\x28\xb5\x2f\xfd")) return false;
  const auto flags = static_cast<unsigned char>(bytes[4]);
  const bool single = (flags & 0x20) != 0;
  constexpr size_t dictionary_bytes[] = {0, 1, 2, 4};
  const size_t size_bytes = (flags >> 6) ? (1u << (flags >> 6)) : (single ? 1 : 0);
  // scene_io.cpp requires a known decompressed size.
  if ((flags & 0x08) || !size_bytes) return false;
  const size_t block = 5 + !single + dictionary_bytes[flags & 3] + size_bytes;
  if (bytes.size() < block + 3) return false;
  const auto *data = reinterpret_cast<const unsigned char *>(bytes.data() + block);
  const unsigned header = data[0] | (data[1] << 8) | (data[2] << 16);
  const unsigned type = (header >> 1) & 3;
  const unsigned size = header >> 3;
  if (type == 3 || size > 128 * 1024) return false;
  const unsigned payload = type == 1 ? 1 : size;  // Run-length blocks store one repeated byte.
  const unsigned next = (header & 1) ? 0 : 3;
  return file_size >= block + 3 + payload + next + ((flags & 4) ? 4 : 0);
}

bool scene_header(const Path &file) {
  if (to_lower(file.extension().u8string()) != ".scene" || !disk::is_regular_file(file)) return false;
  std::ifstream input(file, std::ios::binary);
  char prefix[21];  // At most 18 frame header bytes and three first-block header bytes.
  input.read(prefix, sizeof(prefix));
  const std::string_view bytes(prefix, static_cast<size_t>(input.gcount()));
  if (bytes.find("blendity_scene 1\n") == 0 || bytes.find("blendity_scene 1\r\n") == 0) return true;
  return compressed_header(bytes, disk::file_size(file));
}

Path explicit_root(const std::string &name) {
  const auto path = disk::u8path(name);
  if (disk::is_directory(path)) return disk::canonical(path);
  if (!disk::is_regular_file(disk::symlink_status(path))) return {};
  const auto root = disk::canonical(path).parent_path();
  if (to_lower(path.filename().u8string()) != "blendity.project" ||
      !disk::equivalent(path, root / "Blendity.project")) return {};
  return root;
}

Dispatch resolve_target(const Request &request) {
  if (request.scene.empty() && request.project.empty()) return failure("Select a project or scene.");
  for (const auto *name : {&request.project, &request.scene})
    if (name->find_first_of("\r\n\0", 0, 3) != name->npos) return failure("Invalid project or scene path.");

  Path root, scene;
  if (!request.project.empty()) {
    root = explicit_root(request.project);
    if (root.empty() || !hub_recovery::project_root(root)) return failure("Choose an existing Blendity project.");
  }
  if (!request.scene.empty()) {
    scene = disk::canonical(disk::u8path(request.scene));
    if (!scene_header(scene)) return failure("Choose a readable Blendity scene.");
    // An explicit project also covers Locate, where the original scene is outside the project.
    if (root.empty()) {
      for (auto dir = scene.parent_path(); dir.has_relative_path(); dir = dir.parent_path()) {
        if (dir.filename() != "Assets") continue;
        root = dir.parent_path();
        if (hub_recovery::project_root(root)) break;
        root.clear();
      }
      if (root.empty()) return {{Action::Cancel, {}, scene.generic_u8string()}, Prompt::Recovery, {}};
      if (!project_files::inside_assets(root.generic_u8string(), scene.generic_u8string()))
        return failure("The scene is outside the project's Assets folder.");
    }
  }
  return {{Action::Open, root.generic_u8string(), scene.generic_u8string()}, Prompt::None, {}};
}
}  // namespace

Dispatch dispatch_installed(const Request &request, const std::vector<hub_editors::Editor> &installed,
                            StartEditor start, bool handed_off) try {
  auto target = resolve_target(request);
  if (request.review) {
    const auto &r = *request.review;
    const auto &entry = r.entry;
    const bool choice = r.choice == RestoreChoice::Review || r.choice == RestoreChoice::Both ||
                        r.choice == RestoreChoice::EngineOnly;
    if (target.result.action != Action::Open || !choice || r.scene_digest.size() != 64 ||
        r.project != request.project || r.file != request.scene ||
        disk::u8path(r.project).generic_u8string() != target.result.project ||
        disk::u8path(r.file).generic_u8string() != target.result.scene ||
        !project_files::inside_assets(r.project, r.file) ||
        r.cache.empty() || r.cache != history_session::cache(hub_projects::preferences(), r.project) ||
        entry.change.stream.empty() || !entry.change.revision || !entry.bytes ||
        entry.sha256.size() != 64 || entry.change.content_id != entry.sha256)
      return failure("Mesh recovery selection changed. Choose the closed scene and revision again.");
  }
  if (target.result.action != Action::Open) return target;
  const auto &result = target.result;
  const auto plan = hub_versions::resolve(result.project, installed);
  // The installation registry cannot establish support for transferring this
  // in-process selection. Never launch a different binary with a plain open.
  if (request.review && plan.status == hub_versions::Status::Choose)
    return failure("Choose an available preferred editor in Installations, then select this revision again in Recovery.");
  if (request.review && plan.selected() && !plan.selected()->current)
    return {{Action::Error, {}, {}}, Prompt::None,
            "Mesh recovery cannot switch editors. Start Blendity " + plan.selected()->version +
            " and select this scene and revision in Recovery, or choose this editor in Installations."};
  if (plan.status == hub_versions::Status::Choose)
    return {{Action::Cancel, result.project, result.scene}, Prompt::Installations, {}};
  const auto *editor = plan.selected();
  if (!editor) return failure("Cannot read the project's editor preference.");
  const auto exe = disk::u8path(editor->executable);
  if (!exe.is_absolute() || !disk::is_regular_file(exe) || !disk::file_size(exe))
    return failure("The selected editor is unavailable.");
  if (editor->current) return target;
  if (handed_off) return failure("The installed editor does not match its registered version.");
  std::vector<std::string> args{editor->executable, "--editor-handoff", "--project", result.project};
  if (!result.scene.empty()) args.insert(args.end(), {"--scene", result.scene});
  if (!request.layout.empty()) args.insert(args.end(), {"--layout", request.layout});
  if (request.scale > 0) args.insert(args.end(), {"--scale", std::to_string(request.scale)});
  if (!start || !start(args)) return failure("Could not start the selected editor.");
  return {{Action::Handled, {}, {}}, Prompt::None, {}};
} catch (const std::exception &) {
  return failure("Cannot access the selected project, scene or editor.");
}

Dispatch dispatch_target(const Request &request) try {
  const auto &args = launch::status().args;
  const bool handed_off = std::find(args.begin(), args.end(), "--editor-handoff") != args.end();
  return dispatch_installed(request, hub_editors::discover(), sys::start_program, handed_off);
} catch (const std::exception &) {
  return failure("Cannot read the list of installed editors.");
}

Result open_target(const Request &request) {
  const auto target = dispatch_target(request);
  if (target.prompt != Prompt::None)
    return run_prompt({target.result.project, target.result.scene, request.scale, request.layout}, target.prompt);
  if (!target.error.empty()) Log::warn("%s", target.error.c_str());
  return target.result;
}

}  // namespace bl::startup
