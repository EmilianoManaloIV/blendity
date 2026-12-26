// SPDX-License-Identifier: GPL-2.0-or-later
#include "profiles.h"
#include "../../core/math.h"
#include "../../../extern/fast_float/fast_float.h"

#include <charconv>
#include <limits>
#include <locale>
#include <sstream>
#include <system_error>
#include <type_traits>

namespace bl::ac123 {
namespace {
struct Preset {
  const char *key, *name;
  ProfileSettings defaults;
};

// New fits use these defaults. Saved p1 records supply every setting explicitly.
constexpr Preset presets[] = {
    {"architecture", "Architecture", {ProfileId::Architecture, 32, 0, .02, .01, false}},
    {"furniture", "Furniture", {ProfileId::Furniture, 16, 0, .025, .015, false}},
    {"stairs", "Stairs", {ProfileId::Stairs, 48, 0, .20, .005, false}},
    {"terrain", "Terrain", {ProfileId::Terrain, 64, 0, .05, .03, false}},
    {"props", "Props", {ProfileId::Props, 8, 0, .03, .02, false}},
    {"quest", "VRChat Quest", {ProfileId::VRChatQuest, 4, 0, .05, .03, false}},
    {"accuracy", "High Accuracy", {ProfileId::HighAccuracy, 64, 0, .001, .001, false}},
    {"moving", "Moving Objects", {ProfileId::MovingObjects, 12, 0, .015, .01, true}},
};

const Preset *lookup(ProfileId id) {
  for (const auto &preset : presets)
    if (preset.defaults.id == id) return &preset;
  return nullptr;
}

bool valid(const ProfileSettings &s) {
  auto distance = [](double d) { return finite_bits(d) && d >= 0 && d <= 1000000; };
  return lookup(s.id) && s.limit >= 1 && finite_bits(s.padding) &&
         s.padding >= 0 && s.padding <= 1 && distance(s.max_missed) && distance(s.max_excess);
}

template<class T> std::string number(T value) {
  if (value == 0) return "0";
#if defined(__cpp_lib_to_chars) || (defined(_MSC_VER) && _MSC_VER >= 1924)
  char buffer[64];
  const auto result = std::to_chars(buffer, buffer + sizeof(buffer), value);
  return {buffer, result.ptr};
#else
  if constexpr (std::is_integral_v<T>) return std::to_string(value);
  // Older libc++ has no floating-point to_chars. Keep displayed defaults readable.
  for (int digits = 1; ; ++digits) {
    std::stringstream stream;
    stream.imbue(std::locale::classic());
    stream.precision(digits);
    stream << value;
    T parsed{};
    if (digits == std::numeric_limits<T>::max_digits10 || (stream >> parsed && parsed == value))
      return stream.str();
  }
#endif
}

template<class T> bool read_number(std::string_view &text, T &value) {
  const auto end = text.data() + text.size();
  const auto result = [&] {
    if constexpr (std::is_integral_v<T>) return std::from_chars(text.data(), end, value);
    else return fast_float::from_chars(text.data(), end, value);
  }();
  if (result.ec != std::errc{} || result.ptr == end || *result.ptr != '/') return false;
  text.remove_prefix(result.ptr - text.data() + 1);
  return true;
}
}  // namespace

ProfileSettings profile_defaults(ProfileId id) {
  if (auto p = lookup(id)) return p->defaults;
  return {id, 0, 0, 0, 0, false};
}

const char *profile_name(ProfileId id) {
  if (auto p = lookup(id)) return p->name;
  return "Unknown profile";
}

std::string encode_profile(const ProfileSettings &s) {
  if (!valid(s)) return {};
  return std::string("p1/") + lookup(s.id)->key + "/" + number(s.limit) + "/" + number(s.padding) +
         "/" + number(s.max_missed) + "/" + number(s.max_excess) + (s.moving ? "/1" : "/0");
}

bool decode_profile(std::string_view text, ProfileSettings &out) {
  if (text.size() > 128 || text.substr(0, 3) != "p1/") return false;
  text.remove_prefix(3);
  const auto split = text.find('/');
  if (split == text.npos) return false;
  const auto key = text.substr(0, split);
  text.remove_prefix(split + 1);
  for (const auto &preset : presets) {
    if (key != preset.key) continue;
    auto s = preset.defaults;
    if (!read_number(text, s.limit) || !read_number(text, s.padding) ||
        !read_number(text, s.max_missed) || !read_number(text, s.max_excess) ||
        (text != "0" && text != "1") || !valid(s)) return false;
    s.moving = text == "1";
    out = s;
    return true;
  }
  return false;
}

std::string describe_profile(const ProfileSettings &s) {
  if (!valid(s)) return "Invalid profile settings";
  const auto d = profile_defaults(s.id);
  std::string summary = profile_name(s.id);
  auto field = [&](const char *label, auto value, auto base, const char *unit) {
    summary += ", " + std::string(label) + " " + number(value) + unit;
    if (value != base) summary += " (was " + number(base) + unit + ")";
  };
  if (s.limit == std::numeric_limits<int>::max()) summary += ", automatic part count";
  else field("part limit", s.limit, d.limit, "");
  field("padding", s.padding, d.padding, " m");
  field("max missed", s.max_missed, d.max_missed, " m");
  field("max excess", s.max_excess, d.max_excess, " m");
  summary += s.moving ? ", moving on" : ", moving off";
  if (s.moving != d.moving) summary += d.moving ? " (was on)" : " (was off)";
  summary += ". Tighter bounds may require more parts and increase collision cost. "
             "A low limit can prevent a fit.";
  if (s.id == ProfileId::VRChatQuest) summary += " Quest performance requires device testing.";
  return summary;
}
}  // namespace bl::ac123
