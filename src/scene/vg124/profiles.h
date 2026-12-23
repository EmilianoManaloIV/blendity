// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <variant>
#include <vector>

namespace bl::vg124 {

using FieldValue = std::variant<bool, std::int32_t, double, std::string>;
using Fields = std::map<std::string, FieldValue>;

struct Profile {
  std::uint64_t id = 0;
  std::string label;
  std::string purpose;
  std::uint32_t version = 1;
  std::string key; // Opaque local lookup only. Never a path or command.
  Fields fields;
};

struct Binding {
  std::uint64_t profile_id = 0;
  bool enabled = true;
  Fields overrides;
};

struct ProfileCatalog {
  std::vector<Profile> profiles;
  // Optional overrides indexed by group ID and the decimal ID from Group.profile_keys.
  std::map<std::uint64_t, std::map<std::string, Binding>> bindings;
};

enum class ProfileTarget { Blendity, Unity, Godot, Unreal, Blender };
enum class BindingStatus { Ready, Disabled, Missing, Invalid, Unsupported, Unbound };
struct ResolvedBinding {
  BindingStatus status = BindingStatus::Invalid;
  Profile profile;
};

struct Parameter {
  FieldValue initial;
  std::string unit;
  double minimum = 0, maximum = 0;
};
struct Purpose {
  std::string name;
  std::map<std::string, Parameter> parameters;
  bool needs_local;
};
const std::vector<Purpose> &profile_purposes();
BindingStatus profile_support(const Profile &profile, ProfileTarget target);
bool valid_profile(const Profile &profile);
bool valid_binding(const Binding &binding);
bool valid_catalog(const ProfileCatalog &catalog);

// Caller supplies local_bound only after matching purpose, version, key and effective
// fields to a trusted local asset or handler. Never read this flag from a peer.
ResolvedBinding resolve_binding(const std::vector<Profile> &profiles, const Binding &binding,
                                ProfileTarget target, bool local_bound = false);
ResolvedBinding resolve_binding(const ProfileCatalog &catalog, std::uint64_t group,
                                const std::string &profile_key, ProfileTarget target,
                                bool local_bound = false);

// Explicit tags preserve integer vs floating point through text transports.
struct FieldRecord {
  std::string name, type, value;
};
bool encode_fields(const Fields &fields, std::vector<FieldRecord> &records);
bool decode_fields(const std::vector<FieldRecord> &records, Fields &fields);

} // namespace bl::vg124
