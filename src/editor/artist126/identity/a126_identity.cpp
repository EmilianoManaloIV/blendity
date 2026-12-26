// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_identity.h"

#include "../../../scene/ll125/ll125_identity.h"

#include <cstdint>
#include <utility>

namespace bl::artist126::identity {
namespace {

std::string scope_path(const Scope &scope)
{
  return scope.project + "/" + scope.branch + "/" + scope.scene;
}

std::string placement_footer(std::string_view body)
{
  // ADR 0212 uses a checksum to catch damaged local identity records.
  std::uint64_t checksum = 14695981039346656037ULL;
  for (unsigned char byte : body) checksum = (checksum ^ byte) * 1099511628211ULL;
  return "END/" + std::to_string(checksum) + "\n";
}

}  // namespace

bool operator==(const Scope &left, const Scope &right)
{
  return left.project == right.project && left.branch == right.branch && left.scene == right.scene;
}

bool valid_token(std::string_view value)
{
  if (value.empty() || value.size() > 128) return false;
  for (char c : value) {
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
        (c >= '0' && c <= '9') || c == '_' || c == '-') continue;
    return false;
  }
  return true;
}

bool valid_scope(const Scope &scope)
{
  return valid_token(scope.project) && valid_token(scope.branch) && valid_token(scope.scene);
}

bool valid_target(const Target &target)
{
  return valid_scope(target.scope) && valid_token(target.object) && valid_token(target.component) &&
         (target.asset.empty() || valid_token(target.asset));
}

std::string route_key(const Target &target)
{
  if (!valid_target(target)) return {};
  return "v126/binding/" + scope_path(target.scope) + "/" + target.object + "/" + target.component;
}

std::string asset_key(const Scope &scope, std::string_view kind_qualified_asset)
{
  if (!valid_scope(scope) || !valid_token(kind_qualified_asset)) return {};
  return "v126/asset/" + scope_path(scope) + "/" + std::string(kind_qualified_asset);
}

std::optional<Target> from_legacy(const Scope &scope, const ll125::IdentityKey &key,
                                  std::string_view kind_qualified_asset)
{
  if (scope.scene != key.scene || !valid_token(key.source)) return std::nullopt;
  Target target{scope, key.instance, key.submesh, std::string(kind_qualified_asset)};
  if (!valid_target(target)) return std::nullopt;
  return target;
}

PlacementIds::PlacementIds(Scope scope) : scope_(std::move(scope))
{
}

bool PlacementIds::register_existing(std::string_view object)
{
  return valid_scope(scope_) && valid_token(object) && used_.emplace(object).second;
}

std::optional<Target> PlacementIds::duplicate(const Target &source, std::string_view fresh_object)
{
  if (!valid_target(source) || !(source.scope == scope_) || !used_.count(source.object) ||
      !valid_token(fresh_object)) return std::nullopt;
  Target copy = source;
  copy.object = fresh_object;
  if (!register_existing(copy.object)) return std::nullopt;
  return copy;
}

std::string PlacementIds::save() const
{
  if (!valid_scope(scope_)) return {};
  std::string snapshot = "LLPLACEMENT1/" + scope_path(scope_) + "\n";
  for (const auto &object : used_) snapshot += object + "\n";
  return snapshot + placement_footer(snapshot);
}

bool PlacementIds::load(std::string_view snapshot)
{
  if (!valid_scope(scope_) || loaded_ || !used_.empty()) return false;
  const std::string header = "LLPLACEMENT1/" + scope_path(scope_) + "\n";
  if (snapshot.substr(0, header.size()) != header) return false;
  const auto footer = snapshot.rfind("\nEND/");
  if (footer == snapshot.npos || snapshot.substr(footer + 1) !=
      placement_footer(snapshot.substr(0, footer + 1))) return false;
  snapshot = snapshot.substr(header.size(), footer + 1 - header.size());

  std::set<std::string, std::less<>> staged;
  while (!snapshot.empty()) {
    const auto end = snapshot.find('\n');
    if (end == snapshot.npos) return false;
    const auto object = snapshot.substr(0, end);
    if (!valid_token(object) || !staged.emplace(object).second) return false;
    snapshot.remove_prefix(end + 1);
  }
  used_.swap(staged);
  loaded_ = true;
  return true;
}

}  // namespace bl::artist126::identity
