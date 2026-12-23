// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/vg124/profiles.h"
#include <limits>

void run_vg124_1012_tests() {
  using namespace bl::vg124;
  using S = BindingStatus;
  using T = ProfileTarget;
  CHECK(profile_purposes().size() == 13);
  for (const auto &spec : profile_purposes()) {
    Profile p{42, "Hall", spec.name, 1, "", {}};
    for (auto target : {T::Blendity, T::Unity, T::Godot, T::Unreal}) {
      auto result = resolve_binding({p}, {42, true, {}}, target, true);
      CHECK(result.status == (spec.needs_local ? S::Unbound : S::Ready));
      CHECK(result.profile.fields.size() == spec.parameters.size());
      for (const auto &[name, parameter] : spec.parameters)
        CHECK(result.profile.fields.at(name) == parameter.initial);
    }
    p.key = "game.hall";
    CHECK(profile_support(p, T::Unity) == S::Unbound);
    CHECK(resolve_binding({p}, {42, true, {}}, T::Blender, true).status == S::Unsupported);
    CHECK(resolve_binding({p}, {42, true, {}}, T::Godot, true).status == S::Ready);
  }

  for (const auto &spec : profile_purposes()) {
    if (spec.name == "trigger") {
      CHECK(spec.needs_local);
      CHECK(std::get<bool>(spec.parameters.at("enter").initial));
      CHECK(!std::get<bool>(spec.parameters.at("stay").initial));
      CHECK(spec.parameters.at("cooldown").unit == "s");
    }
    if (spec.name == "water") {
      CHECK(!spec.needs_local);
      CHECK(spec.parameters.at("surface").unit == "m");
    }
  }
  CHECK(profile_support({1, "", "trigger", 1, "", {}}, T::Unity) == S::Unbound);
  CHECK(profile_support({1, "", "water", 1, "", {}}, T::Unity) == S::Ready);

  Fields limit{{"title", std::string("\xc3\xa9\xe6\xb0\xb4\xf0\x9f\x8c\x8a")}};
  for (int i = 1; i < 64; ++i) limit.emplace("field_" + std::to_string(i), i);
  std::vector<FieldRecord> boundary;
  Fields restored;
  CHECK(encode_fields(limit, boundary) && boundary.size() == 64);
  CHECK(decode_fields(boundary, restored) && restored == limit);
  limit.emplace("extra", true);
  CHECK(!encode_fields(limit, boundary) && boundary.size() == 64);
  boundary.push_back({"extra", "bool", "true"});
  limit.erase("extra");
  CHECK(!decode_fields(boundary, restored) && restored == limit);

  Profile audio{42, "Hall", "audio", 1, "hall", {{"gain", 0.5}}};
  ProfileCatalog catalog{{audio}, {}};
  catalog.bindings[1]["42"] = {42, true, {{"gain", 0.25}}};
  CHECK(valid_catalog(catalog));
  auto first = resolve_binding(catalog, 1, "42", T::Unity);
  CHECK(first.status == S::Unbound && first.profile.key == "hall");
  CHECK(std::get<double>(first.profile.fields.at("gain")) == 0.25);
  auto second = resolve_binding(catalog, 2, "42", T::Unity, true);
  CHECK(second.status == S::Ready && std::get<double>(second.profile.fields.at("gain")) == 0.5);
  CHECK(catalog.profiles.front().fields == audio.fields);
  CHECK(resolve_binding(catalog, 1, "hall", T::Unity).status == S::Missing);
  CHECK(resolve_binding(catalog, 1, "042", T::Unity).status == S::Missing);
  CHECK(resolve_binding(ProfileCatalog{}, 1, "42", T::Unity).status == S::Missing);
  auto &binding = catalog.bindings[1]["42"];
  binding.enabled = false;
  CHECK(resolve_binding(catalog, 1, "42", T::Unity, true).status == S::Disabled);
  binding.enabled = true;
  for (FieldValue bad : {FieldValue{false}, FieldValue{2.0}, FieldValue{-0.1},
                         FieldValue{std::numeric_limits<double>::infinity()},
                         FieldValue{std::numeric_limits<double>::quiet_NaN()}}) {
    binding.overrides["gain"] = bad;
    CHECK(!valid_catalog(catalog));
    CHECK(resolve_binding(catalog, 1, "42", T::Unity, true).status == S::Invalid);
  }
  binding.overrides.clear();
  catalog.profiles.clear();
  CHECK(valid_catalog(catalog));
  catalog.profiles = {audio, audio};
  CHECK(!valid_catalog(catalog));
  CHECK(resolve_binding(catalog, 1, "42", T::Unity).status == S::Invalid);

  Profile custom{7, "Gate", "custom", 1, "open.gate",
                 {{"armed", true}, {"count", -1}, {"amount", 1.0 / 3},
                  {"label", std::string("Gate\n\"A\"")}}};
  std::vector<FieldRecord> records;
  CHECK(encode_fields(custom.fields, records));
  Fields copy;
  CHECK(decode_fields(records, copy) && copy == custom.fields);
  records.push_back(records.front());
  CHECK(!decode_fields(records, copy) && copy == custom.fields);
  CHECK(!decode_fields({{"x", "number", "nan"}}, copy));
  CHECK(!decode_fields({{"x", "number", "1.0x"}}, copy));
  CHECK(!decode_fields({{"x", "int", "2147483648"}}, copy));
  CHECK(!decode_fields({{"x", "script", "run"}}, copy));
  CHECK(!decode_fields({{"x", "string", "\xc0\x80"}}, copy));
  Binding ref{7, true, {}};
  CHECK(resolve_binding({custom}, ref, T::Blendity).status == S::Unbound);
  custom.version = 2;
  CHECK(resolve_binding({custom}, ref, T::Blendity, true).status == S::Unsupported);
  custom.version = 1;
  custom.purpose = "unknown";
  CHECK(resolve_binding({custom}, ref, T::Blendity, true).status == S::Unsupported);
  custom.key = "../script()";
  CHECK(!valid_profile(custom));
}
