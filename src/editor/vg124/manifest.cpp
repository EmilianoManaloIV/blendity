// SPDX-License-Identifier: GPL-2.0-or-later
#include "manifest.h"

#include "../../core/core.h"
#include "../../scene/ac123/save.h"
#include "../../scene/blockout_object.h"
#include "../../scene/scene.h"

#include <atomic>
#include <filesystem>
#include <fstream>
#include <set>

namespace bl::vg124 {
namespace {

namespace fs = std::filesystem;

struct InstalledTriggers {
  Id source = 0;
  std::set<PartId> parts;
};

InstalledTriggers installed_triggers(const GameObject &owner) {
  ac123::Compound set;
  const auto *body = owner.get<Rigidbody>();
  if (!owner.active_in_hierarchy() || blockout_uses_as_piece(owner) || (body && body->enabled) ||
      !ac123::installed_compound(owner, set) || set.moving || !set.dependencies.empty())
    return {};

  InstalledTriggers result;
  const auto world = owner.world_matrix();
  ac123::Part transformed;
  for (const auto &part : set.parts) {
    if (!ac123::world_part(world, part, transformed)) return {};
    if (part.trigger) result.parts.insert(part.id);
  }
  result.source = set.source;
  return result;
}

bool unresolved_owner(OwnerId owner, const char *reason) {
  Log::warn("Volume manifest owner %s: %s", std::to_string(owner).c_str(), reason);
  return false;
}

bool resolve_export_members(const Scene &scene, const std::set<OwnerId> &owners, Model &model) {
  std::set<MemberId> grouped;
  for (const auto &group : model.groups) grouped.insert(group.members.begin(), group.members.end());
  std::map<OwnerId, InstalledTriggers> installed;
  for (auto &member : model.members) {
    if (!grouped.erase(member.id)) continue;
    if (!owners.count(member.owner))
      return unresolved_owner(member.owner, "group member has no exported object token");
    if (member.shape != Shape::TriggerPart && member.shape != Shape::AllTriggers) continue;

    auto [it, inserted] = installed.try_emplace(member.owner);
    if (inserted) it->second = installed_triggers(*scene.find(member.owner));
    const auto &snapshot = it->second;
    if (!snapshot.source || snapshot.parts.empty())
      return unresolved_owner(member.owner, "no transferable installed AC2 triggers");
    if (member.source_revision && member.source_revision != snapshot.source)
      return unresolved_owner(member.owner, "trigger source revision is stale");
    if (member.shape == Shape::TriggerPart && !snapshot.parts.count(member.part))
      return unresolved_owner(member.owner, "referenced AC2 trigger part is unavailable");
    member.source_revision = snapshot.source;
  }
  return grouped.empty();
}

bool companion_path(const std::string &path, fs::path &file) {
  if (path.empty() || path.find('\0') != path.npos) return false;
  file = fs::u8path(path);
  return file.extension() == ".vgmanifest";
}

bool publish(const fs::path &file, const std::string &bytes) {
  // A private directory beside the output keeps simultaneous exports isolated and
  // lets the final rename publish a complete file on the same filesystem.
  static std::atomic<unsigned long long> sequence{0};
  fs::path staging;
  std::error_code error;
  for (int attempt = 0; attempt < 32; ++attempt) {
    staging = file.parent_path() / (".vgmanifest-temp-" + std::to_string(sequence++));
    if (fs::create_directory(staging, error)) break;
    if (error || attempt == 31) return false;
  }
  const auto pending = staging / "companion.vgmanifest";
  std::ofstream stream(pending, std::ios::binary);
  stream.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  stream.close();
  bool ok = static_cast<bool>(stream);
  if (ok) {
    fs::rename(pending, file, error);
    ok = !error;
  }
  if (!ok) fs::remove(pending, error);
  fs::remove(staging, error);
  return ok;
}

ManifestReport preview_error(const char *reason) {
  ManifestReport result;
  result.issues.emplace_back(reason);
  return result;
}

} // namespace

std::vector<ManifestObject> manifest_meshes(const Scene &scene) {
  std::vector<ManifestObject> objects;
  for (const auto &object : scene.objects()) {
    const auto *filter = object->mesh_filter();
    if (!object->id || !filter || !filter->mesh) continue;
    const Id fingerprint = blockout_mesh_hash(*filter->mesh);
    if (fingerprint) objects.push_back({object->id, object->id, fingerprint});
  }
  return objects;
}

bool export_manifest(const Scene &scene, const std::vector<ManifestObject> &objects,
                     const std::string &path) try {
  fs::path file;
  if (!companion_path(path, file)) return false;
  std::set<OwnerId> owners;
  for (const auto &object : objects) {
    if (!scene.find(object.owner)) return unresolved_owner(object.owner, "exported object is missing");
    owners.insert(object.owner);
  }
  Model model = scene.volume_groups;
  if (!resolve_export_members(scene, owners, model)) return false;
  const auto bytes = encode_manifest(model, scene.volume_profiles, objects);
  return !bytes.empty() && publish(file, bytes);
} catch (const fs::filesystem_error &) {
  return false;
}

ManifestReport preview_manifest(const std::string &path,
                                const std::vector<ManifestObject> &imported) try {
  fs::path file;
  if (!companion_path(path, file)) return preview_error("Expected a .vgmanifest companion file");
  std::error_code error;
  if (!fs::is_regular_file(file, error)) return preview_error("Manifest companion is unavailable");
  const auto size = fs::file_size(file, error);
  if (error || size > manifest_max_bytes) return preview_error("Invalid manifest file size");
  std::ifstream stream(file, std::ios::binary);
  std::string bytes(static_cast<size_t>(size), '\0');
  if (!stream.read(bytes.data(), static_cast<std::streamsize>(size)) ||
      stream.peek() != std::char_traits<char>::eof() || stream.bad())
    return preview_error("Could not read complete manifest");
  return inspect_manifest(bytes, imported);
} catch (const fs::filesystem_error &) {
  return preview_error("Manifest companion is unavailable");
}

} // namespace bl::vg124
