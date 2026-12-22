// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <string>
#include <string_view>

namespace bl::ac123 {
enum class ProfileId {
  Architecture, Furniture, Stairs, Terrain, Props, VRChatQuest, HighAccuracy, MovingObjects
};

// Local metres. Moving requests compatible shapes even before a body is attached.
struct ProfileSettings {
  ProfileId id;
  int limit;
  float padding;
  double max_missed, max_excess;
  bool moving;
};

ProfileSettings profile_defaults(ProfileId id);
const char *profile_name(ProfileId id);
std::string describe_profile(const ProfileSettings &settings);

// Persist the complete effective selection alongside the other fit options.
// Invalid selections return an empty record. Failed reads leave out unchanged.
std::string encode_profile(const ProfileSettings &settings);
bool decode_profile(std::string_view record, ProfileSettings &out);
}  // namespace bl::ac123
