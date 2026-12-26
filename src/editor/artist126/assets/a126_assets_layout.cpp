// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_assets_layout.h"

#include <utility>

namespace bl::artist126::assets {
namespace {

const char *folder_for(Kind kind) {
  switch (kind) {
    case Kind::Mesh: return "Blendity/Meshes";
    case Kind::Material: return "Blendity/Materials";
    case Kind::TextureColor: return "Blendity/Textures/Color";
    case Kind::TextureNormal: return "Blendity/Textures/Normals";
    case Kind::TextureMask: return "Blendity/Textures/Masks";
    case Kind::LightTexture: return "Blendity/Lighting/Light Textures";
    case Kind::ReflectionProbe: return "Blendity/Lighting/Reflection Probes";
    case Kind::LightVolume: return "Blendity/Lighting/Light Volumes";
    case Kind::Collider: return "Blendity/Colliders";
    case Kind::Animation: return "Blendity/Animations";
    case Kind::Scene: return "Blendity/Scenes";
    case Kind::Other: return "Blendity/Other";
    // Package scripts require their own native location and execution policy.
    case Kind::Script: return nullptr;
  }
  return nullptr;
}

bool inventory_key(std::string_view path, std::string &key) {
  // Reservations describe existing native files. The adapter checks any native
  // aliases that preserving bytes and folding ASCII here cannot identify.
  std::size_t start = 0;
  while (true) {
    const std::size_t end = path.find('/', start);
    const auto part = path.substr(start, end - start);
    if (part.empty() || part == "." || part == "..") return false;
    if (end == std::string_view::npos) break;
    start = end + 1;
  }

  key.clear();
  key.reserve(path.size());
  for (const unsigned char ch : path) {
    if (ch < 0x20 || ch == 0x7f || ch == '\\' || ch == ':') return false;
    key += ch >= 'A' && ch <= 'Z' ? static_cast<char>(ch - 'A' + 'a') : static_cast<char>(ch);
  }
  return true;
}

class Inventory {
 public:
  bool add(const LayoutEntry &entry) {
    std::string key;
    if (!inventory_key(entry.path, key)) return false;
    std::size_t slash = entry.path.find('/');
    while (slash != std::string::npos) {
      if (!add_one(key.substr(0, slash), {entry.path.substr(0, slash), true})) return false;
      slash = entry.path.find('/', slash + 1);
    }
    return add_one(std::move(key), entry);
  }

  const LayoutEntry *find(std::string_view key) const {
    const auto found = entries_.find(key);
    return found == entries_.end() ? nullptr : &found->second;
  }

  // Keep the spelling of an existing native directory, including on case-sensitive hosts.
  bool folder_path(std::string_view folder, std::string &path) const {
    std::string key;
    if (!path_key(folder, key)) return false;
    path = folder;
    std::size_t slash = key.size();
    while (true) {
      const LayoutEntry *present = find(std::string_view(key).substr(0, slash));
      if (present) {
        if (!present->directory) return false;
        path = present->path + std::string(folder.substr(slash));
        return true;
      }
      if (slash == 0) return true;
      slash = key.rfind('/', slash - 1);
      if (slash == std::string::npos) return true;
    }
  }

 private:
  bool add_one(std::string key, const LayoutEntry &entry) {
    const auto result = entries_.try_emplace(std::move(key), entry);
    return result.first->second.path == entry.path && result.first->second.directory == entry.directory;
  }

  std::map<std::string, LayoutEntry, std::less<>> entries_;
};

bool assign_path(Inventory &inventory, const std::string &folder, const std::string &basename,
                 std::string &target) {
  const std::size_t dot = basename.rfind('.');
  const std::size_t split = dot == 0 || dot == std::string::npos ? basename.size() : dot;
  const std::string directory = folder + "/";
  const std::string extension = basename.substr(split);
  std::size_t stemSize = split;
  for (std::size_t suffix = 1; ; ++suffix) {
    const std::string postfix = suffix == 1 ? extension : "_" + std::to_string(suffix) + extension;
    std::string key;
    target = directory + basename.substr(0, stemSize) + postfix;
    // Keep the extension while making room for a longer collision suffix.
    while (!path_key(target, key)) {
      if (stemSize <= 1) return false;
      target = directory + basename.substr(0, --stemSize) + postfix;
    }
    if (!inventory.find(key)) return inventory.add({target});
  }
}

bool same_asset(const Asset &a, const Asset &b) {
  return a.id == b.id && a.origin == b.origin && a.engineId == b.engineId &&
         a.path == b.path && a.fingerprint == b.fingerprint && a.revision == b.revision &&
         a.kind == b.kind && a.users == b.users && a.originalPath == b.originalPath &&
         a.recoveredAt == b.recoveredAt;
}

}  // namespace

bool preview_layout(const Catalog &catalog, const std::vector<LayoutEntry> &occupied,
                    LayoutPreview &preview) {
  preview = {};
  Inventory inventory;
  for (const LayoutEntry &entry : occupied) {
    if (!inventory.add(entry)) return false;
  }
  LayoutPreview result;
  result.project_ = catalog.project();
  result.destination_ = catalog.destination();
  result.branch_ = catalog.branch();
  if (result.project_.empty() || result.destination_.empty() || result.branch_.empty()) return false;

  // Scripts remain in their packages. Reserve any cataloged script names that
  // also fall within this inventory, even when the native listing omitted them.
  for (const auto &pair : catalog.entries()) {
    const Asset &asset = pair.second;
    if (!asset.recoveredAt && asset.kind == Kind::Script && !inventory.add({asset.path})) return false;
  }

  for (const auto &pair : catalog.entries()) {
    const Asset &asset = pair.second;
    const char *folder = folder_for(asset.kind);
    if (asset.recoveredAt != 0 || !folder) continue;

    std::string sourceKey;
    if (!path_key(asset.path, sourceKey)) return false;
    const LayoutEntry *existing = inventory.find(sourceKey);
    if (!existing || existing->directory || existing->path != asset.path) return false;
    const std::size_t separator = asset.path.rfind('/');
    const std::size_t basename = separator == std::string::npos ? 0 : separator + 1;
    std::string targetFolder;
    if (!inventory.folder_path(folder, targetFolder)) return false;
    if (separator != std::string::npos && asset.path.compare(0, separator, targetFolder) == 0) continue;
    std::string target;
    if (!assign_path(inventory, targetFolder, asset.path.substr(basename), target)) return false;
    result.moves_.push_back({asset, std::move(target)});
  }

  result.valid_ = true;
  preview = std::move(result);
  return true;
}

LayoutResult apply_layout(Catalog &catalog, const std::vector<LayoutEntry> &occupied,
                          const LayoutPreview &preview, const Commit &commit,
                          const CancelLayout &cancel) {
  if (!preview.valid_ || catalog.project() != preview.project_ ||
      catalog.destination() != preview.destination_ || catalog.branch() != preview.branch_) return {};
  LayoutPreview current;
  if (!preview_layout(catalog, occupied, current) || current.moves_.size() != preview.moves_.size()) return {};
  for (std::size_t i = 0; i < current.moves_.size(); ++i) {
    const LayoutMove &move = current.moves_[i];
    const LayoutMove &approved = preview.moves_[i];
    if (move.path != approved.path || !same_asset(move.before, approved.before)) return {};
  }

  std::size_t moved = 0;
  for (const LayoutMove &move : current.moves_) {
    if (cancel && cancel()) return {LayoutStatus::Cancelled, moved};
    if (!commit) return {LayoutStatus::Declined, moved};
    Catalog staged = catalog;
    if (!staged.relocate(move.before, move.path, 0)) return {LayoutStatus::Stale, moved};
    if (!commit(move.before, staged)) return {LayoutStatus::Declined, moved};
    catalog = std::move(staged);
    ++moved;
  }
  return {LayoutStatus::Complete, moved};
}

}  // namespace bl::artist126::assets
