// SPDX-License-Identifier: GPL-2.0-or-later
#include "profiles.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <utility>
#include <limits>
#include <locale>
#include <sstream>
#include <type_traits>
#include "../../../extern/fast_float/fast_float.h"

namespace bl::vg124 {

const std::vector<Purpose> &profile_purposes() {
  static const Parameter zero{0.0, "fraction", 0, 1}, one{1.0, "fraction", 0, 1};
  static const Parameter delay{0.0, "s", 0, 86400}, key{std::string{}, "key"};
  static const Parameter rate{1.0, "points/s", 0, 1e6}, interval{1.0, "s", 0.001, 86400};
  static const std::vector<Purpose> purposes{
      {"post_processing", {{"exposure", {0.0, "EV", -32, 32}},
                           {"tint_r", one}, {"tint_g", one}, {"tint_b", one},
                           {"contrast", {1.0, "ratio", 0, 4}}, {"saturation", {1.0, "ratio", 0, 4}},
                           {"bloom", zero}, {"vignette", zero}, {"smooth", {false, "flag"}}}, false},
      {"trigger", {{"enter", {true, "flag"}}, {"stay", {false, "flag"}}, {"exit", {true, "flag"}},
                   {"cooldown", delay}, {"once_per_visit", {false, "flag"}}}, true},
      {"audio", {{"gain", one}, {"bus", key}, {"fade_in", delay}, {"fade_out", delay},
                 {"reverb", zero}, {"loop", {true, "flag"}}}, true},
      {"environment", {{"fog_density", {0.0, "1/m", 0, 1000}}, {"fog_r", one}, {"fog_g", one},
                       {"fog_b", one}, {"light", {1.0, "ratio", 0, 1000}}}, false},
      {"water", {{"surface", {0.0, "m", -1e9, 1e9}}, {"camera", {true, "flag"}},
                 {"body", {true, "flag"}}}, false},
      {"damage", {{"rate", rate}, {"interval", interval}}, true},
      {"healing", {{"rate", rate}, {"interval", interval}}, true},
      {"interaction", {{"prompt", {std::string{}, "text"}}, {"actor", key}, {"object", key}}, true},
      {"checkpoint", {{"once_per_session", {false, "flag"}}}, true},
      {"streaming", {{"preload", {0.0, "m", 0, 1e9}}, {"release_delay", delay}}, true},
      {"navigation", {{"area", key}, {"cost", {1.0, "ratio", 0.001, 1e6}},
                      {"exclude", {false, "flag"}}}, true},
      {"occlusion", {{"visible_inside", {true, "flag"}}}, true},
      {"custom", {}, true}};
  return purposes;
}

namespace {

const Purpose *schema(const Profile &p) {
  if (p.version != 1) return nullptr;
  for (const auto &purpose : profile_purposes())
    if (p.purpose == purpose.name) return &purpose;
  return nullptr;
}

bool letter(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

bool identifier(const std::string &s) {
  return !s.empty() && s.size() <= 64 && letter(s.front()) &&
         std::all_of(s.begin(), s.end(), [](char c) { return letter(c) || (c >= '0' && c <= '9'); });
}

bool local_key(const std::string &s) {
  return s.size() <= 128 && s.find_first_not_of(
      "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.:-") == std::string::npos;
}

// Reject embedded NUL and malformed scalar values before local lookups or transport.
bool text(const std::string &s, std::size_t limit) {
  if (s.size() > limit) return false;
  for (std::size_t i = 0; i < s.size();) {
    const unsigned char c = s[i++];
    if (!c) return false;
    if (c < 128) continue;
    if (c < 0xc2 || c > 0xf4) return false;
    const int count = c < 0xe0 ? 1 : c < 0xf0 ? 2 : 3;
    unsigned cp = c & (63u >> count);
    for (int j = 0; j < count; ++j) {
      if (i == s.size() || (s[i] & 0xc0) != 0x80) return false;
      cp = (cp << 6) | (s[i++] & 63);
    }
    if ((count == 2 && cp < 0x800) || (count == 3 && cp < 0x10000) ||
        (cp >= 0xd800 && cp <= 0xdfff) || cp > 0x10ffff) return false;
  }
  return true;
}

bool valid_fields(const Fields &fields) {
  if (fields.size() > 64) return false;
  for (const auto &[name, value] : fields) {
    if (!identifier(name) || value.valueless_by_exception()) return false;
    if (auto n = std::get_if<double>(&value); n && !std::isfinite(*n)) return false;
    if (auto s = std::get_if<std::string>(&value); s && !text(*s, 1024)) return false;
  }
  return true;
}

bool matches(const Parameter &parameter, const FieldValue &value) {
  if (value.index() != parameter.initial.index()) return false;
  if (const auto n = std::get_if<double>(&value))
    return *n >= parameter.minimum && *n <= parameter.maximum;
  return parameter.unit != "key" || local_key(std::get<std::string>(value));
}

bool merge(Profile &p, const Binding &b) {
  for (const auto &[name, value] : b.overrides) {
    auto found = p.fields.find(name);
    if (found != p.fields.end() && found->second.index() != value.index()) return false;
    p.fields[name] = value;
  }
  return valid_profile(p);
}

template<typename T> bool parse(const std::string &s, T &value) {
  const char *end = s.data() + s.size();
  auto result = [&] {
    if constexpr (std::is_integral_v<T>) return std::from_chars(s.data(), end, value);
    else return fast_float::from_chars(s.data(), end, value);
  }();
  return result.ec == std::errc{} && result.ptr == end;
}

} // namespace

bool valid_profile(const Profile &p) {
  if (!p.id || !p.version || !identifier(p.purpose) || !text(p.label, 256) ||
      !local_key(p.key) || !valid_fields(p.fields)) return false;
  const auto *spec = schema(p);
  if (!spec || p.purpose == "custom") return true;
  for (const auto &[name, value] : p.fields) {
    auto field = spec->parameters.find(name);
    if (field == spec->parameters.end() || !matches(field->second, value)) return false;
  }
  return true;
}

bool valid_binding(const Binding &b) {
  return b.profile_id && valid_fields(b.overrides);
}

bool valid_catalog(const ProfileCatalog &catalog) {
  std::map<std::uint64_t, const Profile *> index;
  for (const auto &p : catalog.profiles)
    if (!valid_profile(p) || !index.emplace(p.id, &p).second) return false;
  for (const auto &[group, bindings] : catalog.bindings) {
    if (!group) return false;
    for (const auto &[name, binding] : bindings) {
      if (!valid_binding(binding) || name != std::to_string(binding.profile_id)) return false;
      auto it = index.find(binding.profile_id);
      if (it == index.end()) continue; // Keep unresolved overrides for repair.
      Profile copy = *it->second;
      if (!merge(copy, binding)) return false;
    }
  }
  return true;
}

BindingStatus profile_support(const Profile &p, ProfileTarget target) {
  if (!valid_profile(p)) return BindingStatus::Invalid;
  const auto *spec = schema(p);
  if (!spec) return BindingStatus::Unsupported;
  switch (target) {
    case ProfileTarget::Blendity:
    case ProfileTarget::Unity:
    case ProfileTarget::Godot:
    case ProfileTarget::Unreal:
      return spec->needs_local || !p.key.empty() ? BindingStatus::Unbound : BindingStatus::Ready;
    default: return BindingStatus::Unsupported;
  }
}

ResolvedBinding resolve_binding(const std::vector<Profile> &profiles, const Binding &b,
                                ProfileTarget target, bool local_bound) {
  if (!valid_binding(b)) return {};
  const Profile *source = nullptr;
  for (const auto &p : profiles) {
    if (p.id != b.profile_id) continue;
    if (source) return {};
    source = &p;
  }
  if (!source) return {BindingStatus::Missing, {}};
  Profile p = *source;
  if (!valid_profile(p) || !merge(p, b)) return {};
  if (const auto *spec = schema(p))
    for (const auto &[name, param] : spec->parameters) p.fields.emplace(name, param.initial);
  auto status = profile_support(p, target);
  if (status == BindingStatus::Unbound && local_bound && !p.key.empty()) status = BindingStatus::Ready;
  if (!b.enabled) status = BindingStatus::Disabled;
  return {status, std::move(p)};
}

ResolvedBinding resolve_binding(const ProfileCatalog &catalog, std::uint64_t group,
                                const std::string &key, ProfileTarget target, bool local_bound) {
  if (!group || key.empty()) return {};
  std::uint64_t id = 0;
  if (!parse(key, id) || !id || key != std::to_string(id)) return {BindingStatus::Missing, {}};
  Binding b{id, true, {}};
  auto row = catalog.bindings.find(group);
  if (row != catalog.bindings.end()) {
    auto found = row->second.find(key);
    if (found != row->second.end()) b = found->second;
  }
  if (b.profile_id != id) return {};
  return resolve_binding(catalog.profiles, b, target, local_bound);
}

bool encode_fields(const Fields &fields, std::vector<FieldRecord> &records) {
  if (!valid_fields(fields)) return false;
  std::vector<FieldRecord> out;
  for (const auto &[name, value] : fields) {
    if (auto flag = std::get_if<bool>(&value)) out.push_back({name, "bool", *flag ? "true" : "false"});
    else if (auto i = std::get_if<std::int32_t>(&value)) out.push_back({name, "int", std::to_string(*i)});
    else if (auto n = std::get_if<double>(&value)) {
      std::ostringstream stream;
      stream.imbue(std::locale::classic());
      stream.precision(std::numeric_limits<double>::max_digits10);
      stream << *n;
      out.push_back({name, "number", stream.str()});
    }
    else out.push_back({name, "string", std::get<std::string>(value)});
  }
  records.swap(out);
  return true;
}

bool decode_fields(const std::vector<FieldRecord> &records, Fields &fields) {
  if (records.size() > 64) return false;
  Fields out;
  for (const auto &[name, type, s] : records) {
    if (!identifier(name) || s.size() > 1024) return false;
    FieldValue value;
    std::int32_t i;
    double n;
    if (type == "bool" && (s == "true" || s == "false")) value = s == "true";
    else if (type == "int" && parse(s, i)) value = i;
    else if (type == "number" && parse(s, n)) value = n;
    else if (type == "string") value = s;
    else return false;
    if (!out.emplace(name, std::move(value)).second) return false;
  }
  if (!valid_fields(out)) return false;
  fields.swap(out);
  return true;
}

} // namespace bl::vg124
