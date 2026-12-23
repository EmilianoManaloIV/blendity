// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/vg124/audio.h"
#include "../../src/scene/vg124/blend.h"

#include <initializer_list>
#include <utility>

namespace {

using namespace bl::vg124;

constexpr int mix_rate = 32768;
constexpr double tolerance = 1e-6;

AudioClipPtr clip(std::initializer_list<float> samples, int rate = mix_rate) {
  auto sound = std::make_shared<AudioClip>();
  sound->rate = rate;
  sound->stereo = samples;
  return sound;
}

Group zone(GroupId id, std::uint64_t profile_id) {
  Group group;
  group.id = id;
  group.profile_keys = {std::to_string(profile_id)};
  return group;
}

Profile ambience(std::uint64_t id, const char *key, Fields fields = {}) {
  Profile profile;
  profile.id = id;
  profile.purpose = "audio";
  profile.key = key;
  profile.fields = std::move(fields);
  return profile;
}

BindingStatus status_of(const AudioMix &mix, GroupId id) {
  auto entry = mix.status.find(id);
  CHECK(entry != mix.status.end());
  return entry != mix.status.end() ? entry->second : BindingStatus::Invalid;
}

double gain_of(const AudioMix &mix, const char *key) {
  auto entry = mix.gains.find(key);
  return entry != mix.gains.end() ? entry->second : 0.0;
}

void check_samples(const AudioMix &mix, std::initializer_list<float> expected) {
  CHECK(mix.stereo.size() == expected.size());
  if (mix.stereo.size() != expected.size()) return;
  std::size_t index = 0;
  for (float sample : expected) {
    CHECK_NEAR(mix.stereo[index], sample, tolerance);
    ++index;
  }
}

struct AudioFixture {
  AudioState state;
  AudioProject project;
  ProfileCatalog catalog;
  Model model;
  Point listener{90, {}, Target::Listener, 0};

  AudioMix mix(const std::map<GroupId, double> &depths, std::size_t frames = 1) {
    return mix_audio_zones(state, project, catalog, model, listener, depths, frames, mix_rate);
  }

  void add_rain(Fields fields = {}) {
    model.groups.push_back(zone(7, 11));
    catalog.profiles.push_back(ambience(11, "rain", std::move(fields)));
    project.clips["rain"] = clip({1, -1});
  }
};

} // namespace

void run_vg124_1037_tests() {
  test("1037 audio zones: walking through a doorway blends and exits to baseline", [] {
    AudioFixture f;
    Group workshop = zone(7, 11);
    workshop.blend_distance = 1;
    Group hall = zone(8, 12);
    hall.blend_distance = 2;
    hall.priority = 3;
    hall.transition_seconds = 4.0f / mix_rate;
    f.model.groups = {workshop, hall};
    f.catalog.profiles = {ambience(11, "tools"), ambience(12, "hall", {{"fade_in", 0.0}})};
    f.project.clips = {{"tools", clip({1, 0})}, {"hall", clip({0, 1})}};

    const std::vector<BlendBox> workshop_rooms{{{-4, -4, -4}, {2, 4, 4}}};
    const std::vector<BlendBox> hall_rooms{{{0, -4, -4}, {4, 4, 4}}};
    auto walk = [&](float x, std::size_t frames = 1) {
      f.listener.position = {x, 0, 0};
      std::map<GroupId, double> depths;
      const double workshop_depth = union_depth(f.listener.position, workshop_rooms);
      const double hall_depth = union_depth(f.listener.position, hall_rooms);
      if (workshop_depth >= 0) depths.emplace(workshop.id, workshop_depth);
      if (hall_depth >= 0) depths.emplace(hall.id, hall_depth);
      return f.mix(depths, frames);
    };

    check_samples(walk(-1), {1, 0});
    const AudioMix doorway = walk(0.5f);
    CHECK(status_of(doorway, 7) == BindingStatus::Ready);
    CHECK(status_of(doorway, 8) == BindingStatus::Ready);
    check_samples(doorway, {0.75f, 0.25f});
    CHECK_NEAR(gain_of(doorway, "tools"), 0.75, tolerance);
    CHECK_NEAR(gain_of(doorway, "hall"), 0.25, tolerance);
    check_samples(walk(2), {0, 1});

    const AudioMix exit = walk(5, 4);
    CHECK(exit.stereo.size() == 8);
    if (exit.stereo.size() == 8) {
      CHECK(exit.stereo[1] <= 1 && exit.stereo[1] > exit.stereo[3]);
      CHECK(exit.stereo[3] > exit.stereo[5]);
      CHECK(exit.stereo[5] > exit.stereo[7]);
      CHECK_NEAR(exit.stereo[7], 0, tolerance);
    }
    CHECK_NEAR(gain_of(exit, "hall"), 0, tolerance);
    check_samples(walk(5, 2), {0, 0, 0, 0});
  });

  test("1037 audio zones: priority ties use the smaller group ID and keep peaks bounded", [] {
    AudioFixture f;
    Group lower_id = zone(7, 11);
    lower_id.weight = 0.5f;
    Group higher_id = zone(8, 12);
    f.model.groups = {higher_id, lower_id};
    f.catalog.profiles = {ambience(11, "lower"), ambience(12, "higher")};
    f.project.clips = {{"lower", clip({1, 1})}, {"higher", clip({1, 1})}};
    const AudioMix tied = f.mix({{7, 1}, {8, 1}}, 2);
    CHECK_NEAR(gain_of(tied, "lower"), 0.5, tolerance);
    CHECK_NEAR(gain_of(tied, "higher"), 0.5, tolerance);
    check_samples(tied, {1, 1, 1, 1});

    f.model.groups[0].priority = 1;
    const AudioMix higher = f.mix({{7, 1}, {8, 1}});
    CHECK_NEAR(gain_of(higher, "lower"), 0, tolerance);
    CHECK_NEAR(gain_of(higher, "higher"), 1, tolerance);
    check_samples(higher, {1, 1});
  });

  test("1037 audio zones: shared ambience resamples one continuous loop and resets on switch", [] {
    AudioFixture f;
    f.add_rain();
    f.model.groups.front().weight = 0.5f;
    f.model.groups.push_back(zone(8, 12));
    f.catalog.profiles.push_back(ambience(12, "rain"));
    f.project.clips["rain"] = clip({-1, 1, 1, -1}, mix_rate / 2);

    const std::map<GroupId, double> inside_both{{7, 1}, {8, 1}};
    const AudioMix beginning = f.mix(inside_both, 2);
    CHECK_NEAR(gain_of(beginning, "rain"), 1, tolerance);
    check_samples(beginning, {-1, 1, 0, 0});
    check_samples(f.mix({{8, 1}}, 3), {1, -1, 0, 0, -1, 1});

    f.listener.actor = 91;
    check_samples(f.mix(inside_both), {-1, 1});
    check_samples(f.mix(inside_both), {0, 0});
    f.state = {};
    check_samples(f.mix(inside_both), {-1, 1});

    f.listener.target = Target::Camera;
    check_samples(f.mix(inside_both), {0, 0});
    f.listener.target = Target::Listener;
    f.listener.layer = 1;
    for (Group &group : f.model.groups) group.layer_mask = 1u;
    check_samples(f.mix(inside_both), {0, 0});
    f.listener.layer = 0;
    for (Group &group : f.model.groups) group.listeners = false;
    check_samples(f.mix(inside_both), {0, 0});
  });

  test("1037 audio zones: listener exit fades while uncovered cancellation cuts immediately", [] {
    AudioFixture f;
    f.add_rain({{"fade_out", 4.0 / mix_rate}});
    f.model.groups.push_back(zone(8, 12));
    f.catalog.profiles.push_back(ambience(12, "unavailable"));
    const std::map<GroupId, double> inside{{7, 1}};

    const AudioMix entered = f.mix(inside);
    CHECK(entered.status.size() == 1);
    CHECK(status_of(entered, 7) == BindingStatus::Ready);
    check_samples(entered, {1, -1});

    f.state.cancel_retired({{7, f.listener.actor, EventKind::Exit, 1, Target::Listener}}, {});
    const AudioMix exiting = f.mix({});
    CHECK(status_of(exiting, 7) == BindingStatus::Ready);
    CHECK(exiting.status.count(8) == 0);
    check_samples(exiting, {0.75f, -0.75f});

    f.state.cancel_retired({{7, f.listener.actor, EventKind::Cancel, 2, Target::Camera},
                            {7, f.listener.actor + 1, EventKind::Cancel, 2, Target::Listener}}, {});
    check_samples(f.mix({}), {0.5f, -0.5f});

    f.state.cancel_retired({{7, f.listener.actor, EventKind::Cancel, 3, Target::Listener}}, {});
    const AudioMix cancelled = f.mix({});
    CHECK(cancelled.status.empty());
    CHECK(cancelled.gains.empty());
    check_samples(cancelled, {0, 0});
  });

  test("1037 audio zones: cancellation keeps a shared clip alive through surviving coverage", [] {
    AudioFixture f;
    f.add_rain({{"gain", 0.25}, {"fade_out", 1.0}});
    f.model.groups.front().priority = 1;
    f.model.groups.push_back(zone(8, 12));
    f.catalog.profiles.push_back(ambience(12, "rain", {{"fade_out", 1.0}}));
    f.project.clips["rain"] = clip({1, -1, 0.5f, -0.5f, -0.5f, 0.5f, 0.125f, -0.125f});
    const std::map<GroupId, double> both{{7, 1}, {8, 1}};
    const std::map<GroupId, double> remaining{{8, 1}};

    check_samples(f.mix(both), {0.25f, -0.25f});
    f.state.cancel_retired({{7, f.listener.actor, EventKind::Cancel, 1, Target::Listener}}, remaining);
    const AudioMix surviving = f.mix(remaining);
    CHECK(surviving.status.count(7) == 0);
    CHECK(status_of(surviving, 8) == BindingStatus::Ready);
    check_samples(surviving, {0.5f, -0.5f});

    f.state.cancel_retired({{8, f.listener.actor, EventKind::Cancel, 2, Target::Listener}}, remaining);
    check_samples(f.mix(remaining), {-0.5f, 0.5f});
    f.state.cancel_retired({{8, f.listener.actor, EventKind::Cancel, 3, Target::Listener}}, {});
    check_samples(f.mix({}), {0, 0});
    check_samples(f.mix(remaining), {1, -1});
  });

  test("1037 audio zones: fade settings override group duration per sample", [] {
    AudioFixture f;
    f.add_rain({{"fade_in", 4.0 / mix_rate}, {"fade_out", 0.0}});
    f.model.groups.front().transition_seconds = 1;
    const AudioMix first = f.mix({{7, 1}}, 2);
    const AudioMix second = f.mix({{7, 1}}, 2);
    CHECK(first.stereo.size() == 4);
    CHECK(second.stereo.size() == 4);
    if (first.stereo.size() == 4 && second.stereo.size() == 4) {
      CHECK(first.stereo[0] >= 0 && first.stereo[0] < first.stereo[2]);
      CHECK(first.stereo[2] < second.stereo[0]);
      CHECK(second.stereo[0] < second.stereo[2]);
      CHECK_NEAR(second.stereo[2], 1, tolerance);
    }
    CHECK_NEAR(gain_of(first, "rain"), 0.5, tolerance);
    CHECK_NEAR(gain_of(second, "rain"), 1, tolerance);
    check_samples(f.mix({}, 2), {0, 0, 0, 0});
  });

  test("1037 audio zones: bus and profile choice are local to the listener mix", [] {
    AudioFixture f;
    f.add_rain({{"bus", std::string("ambience")}, {"gain", 0.75}, {"fade_out", 1.0}});
    f.model.groups.front().profile_keys = {"21", "22", "11", "23"};
    Profile camera = ambience(22, "");
    camera.purpose = "post_processing";
    f.catalog.profiles.push_back(ambience(21, "alternate"));
    f.catalog.profiles.push_back(camera);
    f.catalog.profiles.push_back(ambience(23, "alternate"));
    f.catalog.bindings[7]["21"] = {21, false, {}};
    f.catalog.bindings[7]["11"] = {11, true, {{"gain", 0.5}}};
    f.project.clips["alternate"] = clip({-1, 1});
    f.project.buses = {{"ambience", 0.5}, {"music", 0.95}};
    const auto original_buses = f.project.buses;

    const AudioMix local = f.mix({{7, 1}});
    CHECK(status_of(local, 7) == BindingStatus::Ready);
    CHECK_NEAR(gain_of(local, "rain"), 0.25, tolerance);
    CHECK(gain_of(local, "alternate") == 0);
    check_samples(local, {0.25f, -0.25f});
    CHECK(f.project.buses == original_buses);

    f.project.clips.erase("rain");
    const AudioMix missing = f.mix({{7, 1}});
    CHECK(status_of(missing, 7) == BindingStatus::Unbound);
    check_samples(missing, {0, 0});
    CHECK(f.project.buses == original_buses);
  });

  test("1037 audio zones: wet output uses bounded stereo response and resets history", [] {
    AudioFixture f;
    f.add_rain({{"reverb", 0.5}});
    f.project.clips["rain"] = clip({1, 0.5f, 0, 0, 0, 0, 0, 0});
    f.project.reverbs["rain"] = clip({0, 0, 1, -1, 1, -1});

    check_samples(f.mix({{7, 1}}), {0.5f, 0.25f});
    check_samples(f.mix({{7, 1}}, 2), {0.25f, -0.125f, 0.25f, -0.125f});
    check_samples(f.mix({{7, 1}}, 2), {0, 0, 0.5f, 0.25f});
    f.listener.actor++;
    check_samples(f.mix({{7, 1}}), {0.5f, 0.25f});
    f.state = {};
    check_samples(f.mix({{7, 1}}), {0.5f, 0.25f});

    f.project.reverbs.clear();
    const AudioMix no_impulse = f.mix({{7, 1}});
    CHECK(status_of(no_impulse, 7) == BindingStatus::Unbound);
    check_samples(no_impulse, {0, 0});

    f.project.reverbs["rain"] = clip({1, 1}, mix_rate / 2);
    const AudioMix wrong_rate = f.mix({{7, 1}});
    CHECK(status_of(wrong_rate, 7) == BindingStatus::Unsupported);
    check_samples(wrong_rate, {0, 0});
    auto long_impulse = std::make_shared<AudioClip>();
    long_impulse->rate = mix_rate;
    long_impulse->stereo.assign(2 * 1025, 1.0f);
    f.project.reverbs["rain"] = long_impulse;
    const AudioMix too_long = f.mix({{7, 1}});
    CHECK(status_of(too_long, 7) == BindingStatus::Unsupported);
    check_samples(too_long, {0, 0});
  });

  test("1037 audio zones: invalid bindings and legacy scenes keep zone output silent", [] {
    AudioFixture f;
    const AudioMix legacy = f.mix({}, 2);
    CHECK(legacy.status.empty());
    CHECK(legacy.gains.empty());
    check_samples(legacy, {0, 0, 0, 0});

    f.add_rain();
    const std::map<GroupId, double> depth{{7, 1}};
    auto silent_status = [&](BindingStatus expected) {
      const AudioMix result = f.mix(depth);
      CHECK(status_of(result, 7) == expected);
      check_samples(result, {0, 0});
    };

    check_samples(f.mix(depth), {1, -1});
    f.catalog.profiles.front().fields["gain"] = std::numeric_limits<double>::quiet_NaN();
    silent_status(BindingStatus::Invalid);
    f.catalog.profiles.front().fields = {{"loop", false}};
    silent_status(BindingStatus::Unsupported);
    f.catalog.profiles.front().fields.clear();
    f.project.clips["rain"] = clip({1});
    silent_status(BindingStatus::Unsupported);
    f.project.clips["rain"] = clip({1, -1});
    f.catalog.profiles.front().fields["bus"] = std::string("unknown");
    silent_status(BindingStatus::Unbound);
    f.project.buses["unknown"] = 1.5;
    silent_status(BindingStatus::Invalid);

    f.catalog.profiles.front().fields.clear();
    f.catalog.bindings[7]["11"] = {11, false, {}};
    silent_status(BindingStatus::Disabled);
    f.catalog.bindings.clear();
    f.catalog.profiles.clear();
    silent_status(BindingStatus::Missing);

    f.catalog.profiles.push_back(ambience(11, "rain"));
    check_samples(f.mix(depth), {1, -1});
    Profile duplicate = ambience(11, "alternate");
    duplicate.purpose = "post_processing";
    f.catalog.profiles.insert(f.catalog.profiles.begin(), duplicate);
    silent_status(BindingStatus::Invalid);
    f.catalog.profiles.erase(f.catalog.profiles.begin());
    check_samples(f.mix(depth), {1, -1});
    f.catalog.profiles.push_back(ambience(12, "alternate"));
    f.project.clips["alternate"] = clip({-1, 1});
    f.catalog.bindings[7]["11"] = {12, true, {{"gain", 0.5}}};
    silent_status(BindingStatus::Invalid);
    f.catalog.bindings.clear();
    f.model.groups.push_back(f.model.groups.front());
    check_samples(f.mix(depth), {0, 0});
    f.model.groups.pop_back();
    check_samples(f.mix({{7, std::numeric_limits<double>::quiet_NaN()}}), {0, 0});
    check_samples(f.mix(depth), {1, -1});
  });
}
