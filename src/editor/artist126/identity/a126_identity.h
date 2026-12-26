// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <optional>
#include <set>
#include <string>
#include <string_view>

namespace bl::ll125 {
struct IdentityKey;
}

namespace bl::artist126::identity {

struct Scope {
  std::string project, branch, scene;
};

bool operator==(const Scope &left, const Scope &right);

struct Target {
  Scope scope;
  std::string object, component, asset;
};

bool valid_token(std::string_view value);
bool valid_scope(const Scope &scope);
bool valid_target(const Target &target);

// Keys identify native placements and resources independently. Invalid IDs give an empty key.
std::string route_key(const Target &target);
std::string asset_key(const Scope &scope, std::string_view kind_qualified_asset);

// Reuse persistent v1 placement and component tokens. The trusted caller supplies the project,
// branch and kind-qualified asset, plus any policy that keeps legacy instance IDs unique in the scope.
std::optional<Target> from_legacy(const Scope &scope, const ll125::IdentityKey &key,
                                  std::string_view kind_qualified_asset);

// The native producer assigns the tokens and saves this history with its scene. Reservations are
// never removed during delete or Undo. Reopen the persisted history before introducing new IDs.
class PlacementIds {
 public:
  explicit PlacementIds(Scope scope);
  bool register_existing(std::string_view object);
  std::optional<Target> duplicate(const Target &source, std::string_view fresh_object);
  std::string save() const;
  bool load(std::string_view snapshot);

 private:
  Scope scope_;
  std::set<std::string, std::less<>> used_;
  bool loaded_ = false;
};

}  // namespace bl::artist126::identity
