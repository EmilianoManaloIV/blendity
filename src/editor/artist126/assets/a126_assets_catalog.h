// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <string_view>

namespace bl::artist126::assets {

enum class Kind {
  // Values are part of snapshot version 1.
  Mesh = 0, Material = 1, TextureColor = 2, TextureNormal = 3, TextureMask = 4, LightTexture = 5,
  ReflectionProbe = 6, LightVolume = 7, Collider = 8, Animation = 9, Script = 10, Scene = 11, Other = 12,
};

struct User {
  std::string scene, object;
  bool operator<(const User &other) const;
  bool operator==(const User &other) const;
};

struct Asset {
  std::string id, origin, engineId, path, fingerprint;
  uint64_t revision = 0;
  Kind kind = Kind::Other;
  std::set<User> users;
  std::string originalPath;
  uint64_t recoveredAt = 0;  // UTC seconds. Zero means active.
};

// Portable path key within one native root. Callers also check the actual filesystem.
bool path_key(std::string_view path, std::string &key);

class Catalog {
 public:
  using Entries = std::map<std::string, Asset, std::less<>>;

  Catalog(std::string project, std::string destination, std::string branch);
  const std::string &project() const { return project_; }
  const std::string &destination() const { return destination_; }
  const std::string &branch() const { return branch_; }
  const Entries &entries() const { return entries_; }
  const Asset *find(std::string_view id) const;

  // Record active assets. Updates preserve users and require stable identity and a newer revision.
  // An exact metadata retry at the existing revision succeeds without changing references.
  bool put(Asset asset);
  bool add(std::string_view id, const User &user);
  bool release(std::string_view id, const User &user);

  // Compare all expected fields before updating a staged catalog for a guarded native change.
  // Paths are relative to the active or recovery root, selected by recoveredAt.
  bool relocate(const Asset &expected, std::string path, uint64_t recoveredAt);
  bool erase_recovered(const Asset &expected);

  // Encode one complete snapshot. Load initializes a fresh catalog, even for an empty snapshot.
  // The native caller publishes the encoded bytes in the same transaction as its file changes.
  bool save(std::string &bytes) const;
  bool load(std::string_view bytes);

 private:
  using Index = std::map<std::string, std::string, std::less<>>;
  std::string project_, destination_, branch_;
  Entries entries_;
  Index engineIds_, paths_;
  bool fresh_ = true;

  bool valid_scope() const;
  bool path_available(const std::string &key, std::string_view sameId) const;
  bool insert(Asset asset);
  bool replace(Entries::iterator old, Asset asset);
};

}  // namespace bl::artist126::assets
