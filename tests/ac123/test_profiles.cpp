// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/ac123/profiles.h"

#include <limits>

namespace {
using namespace bl::ac123;

bool same_budget(const ProfileSettings &a, const ProfileSettings &b) {
  return a.limit == b.limit && a.padding == b.padding && a.max_missed == b.max_missed &&
         a.max_excess == b.max_excess && a.moving == b.moving;
}

void check_round_trip(const ProfileSettings &s) {
  const auto record = encode_profile(s);
  CHECK(!record.empty());
  ProfileSettings restored{};
  CHECK(decode_profile(record, restored));
  CHECK(restored.id == s.id && same_budget(restored, s));
  CHECK(encode_profile(restored) == record);
}

void check_rejected(std::string_view record) {
  const ProfileSettings original{ProfileId::Terrain, 19, .375f, .25, .5, true};
  auto out = original;
  CHECK(!decode_profile(record, out));
  CHECK(out.id == original.id && same_budget(out, original));
}
}  // namespace

static void check_profiles() {
  using namespace bl::ac123;
  struct Entry {
    ProfileId id;
    const char *name, *key;
  };
  const Entry entries[] = {
      {ProfileId::Architecture, "Architecture", "architecture"},
      {ProfileId::Furniture, "Furniture", "furniture"},
      {ProfileId::Stairs, "Stairs", "stairs"},
      {ProfileId::Terrain, "Terrain", "terrain"},
      {ProfileId::Props, "Props", "props"},
      {ProfileId::VRChatQuest, "VRChat Quest", "quest"},
      {ProfileId::HighAccuracy, "High Accuracy", "accuracy"},
      {ProfileId::MovingObjects, "Moving Objects", "moving"},
  };
  const auto quest = profile_defaults(ProfileId::VRChatQuest);
  const auto accurate = profile_defaults(ProfileId::HighAccuracy);
  CHECK(profile_defaults(ProfileId::MovingObjects).moving);
  for (const auto &entry : entries) {
    const auto s = profile_defaults(entry.id);
    CHECK(s.id == entry.id);
    CHECK(std::string_view(profile_name(entry.id)) == entry.name);
    CHECK(encode_profile(s).find(std::string("p1/") + entry.key + "/") == 0);
    CHECK(s.limit >= 1 && s.limit <= 64 && s.padding >= 0 && s.padding <= 1);
    CHECK(s.max_missed >= 0 && s.max_missed <= 1e6 && s.max_excess >= 0 && s.max_excess <= 1e6);
    for (const auto &other : entries)
      if (other.id != entry.id) CHECK(!same_budget(s, profile_defaults(other.id)));
    if (entry.id != quest.id) CHECK(quest.limit < s.limit);
    if (entry.id != accurate.id)
      CHECK(accurate.max_missed < s.max_missed && accurate.max_excess < s.max_excess);
    CHECK(describe_profile(s).find("(was ") == std::string::npos);
    check_round_trip(s);
    check_round_trip({entry.id, 23, .12345678f, .1234567890123456, .9876543210987654, !s.moving});
  }

  const auto id = ProfileId::Props;
  const ProfileSettings edited{id, 17, .125f, .25, .5, true};
  CHECK(encode_profile(edited) == "p1/props/17/0.125/0.25/0.5/1");
  const auto summary = describe_profile(edited);
  for (const auto *part : {"Props", "part limit 17 (was 8)", "padding 0.125 m (was 0 m)",
                           "max missed 0.25 m (was 0.03 m)", "max excess 0.5 m (was 0.02 m)",
                           "moving on (was off)", "more parts", "collision cost"})
    CHECK(summary.find(part) != std::string::npos);
  auto stationary = profile_defaults(ProfileId::MovingObjects);
  stationary.moving = false;
  CHECK(describe_profile(stationary).find("moving off (was on)") != std::string::npos);

  check_round_trip({id, 1, 0, 0, 0, false});
  check_round_trip({id, 64, 1, 1e6, 1e6, true});
  CHECK(encode_profile({id, 1, -0.f, -0., -0., false}) == "p1/props/1/0/0/0/0");
  const double nan_value = std::numeric_limits<double>::quiet_NaN();
  const double infinity = std::numeric_limits<double>::infinity();
  CHECK(encode_profile({static_cast<ProfileId>(99), 1, 0, 0, 0, false}).empty());
  check_round_trip({id, std::numeric_limits<int>::max(), 0, 0, 0, false});
  for (int limit : {0, -1}) CHECK(encode_profile({id, limit, 0, 0, 0, false}).empty());
  for (float padding : {-.01f, 1.01f, float(nan_value), float(infinity)})
    CHECK(encode_profile({id, 1, padding, 0, 0, false}).empty());
  for (double error : {-.01, 1000000.01, nan_value, infinity}) {
    CHECK(encode_profile({id, 1, 0, error, 0, false}).empty());
    CHECK(encode_profile({id, 1, 0, 0, error, false}).empty());
  }

  const auto record = encode_profile(edited);
  for (size_t n = 0; n < record.size(); ++n) check_rejected(std::string_view(record).substr(0, n));
  check_rejected(record + '\0');
  check_rejected(record + "/");
  check_rejected("p2/props/1/0/0/0/0");
  check_rejected("p1/unknown/1/0/0/0/0");
  for (const auto *fields : {"0/0/0/0/0", "-1/0/0/0/0", "999999999999/0/0/0/0", "1//0/0/0",
                             "1/0,5/0/0/0", "1/-0.1/0/0/0", "1/1.01/0/0/0", "1/nan/0/0/0",
                             "1/0/-1/0/0", "1/0/0/-1/0", "1/0/1000001/0/0", "1/0/0/1000001/0",
                             "1/0/inf/0/0", "1/0/0/nan/0", "1/0/0/0/2", "1/0/0/0/1 "})
    check_rejected(std::string("p1/props/") + fields);
}

static void check_stairs_distances() {
  using namespace bl::ac123;
  const auto stairs = profile_defaults(ProfileId::Stairs);
  CHECK(stairs.max_missed == .20 && stairs.max_excess == .005);
  const auto summary = describe_profile(stairs);
  CHECK(summary.find("max missed 0.2 m") != std::string::npos);
  CHECK(summary.find("max excess 0.005 m") != std::string::npos);
  CHECK(summary.find("(was ") == std::string::npos);

  ProfileSettings saved{};
  const auto legacy = "p1/stairs/48/0/0.005/0.005/0";
  CHECK(decode_profile(legacy, saved));
  CHECK(saved.id == ProfileId::Stairs && saved.max_missed == .005 && saved.max_excess == .005);
  CHECK(encode_profile(saved) == legacy);
  const auto custom = "p1/stairs/17/0.125/0.25/0.01/1";
  CHECK(decode_profile(custom, saved));
  CHECK(saved.id == ProfileId::Stairs && saved.max_missed == .25 && saved.max_excess == .01);
  CHECK(encode_profile(saved) == custom);
}

void run_ac123_profiles_tests() {
  test("Auto Colliders profiles preserve customized budgets and reject invalid saves", check_profiles);
  test("Stairs allows a 0.2 m rise and preserves saved distances", check_stairs_distances);
}
