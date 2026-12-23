// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/editor/vg124/volume_audio_output.h"
#include "../../src/scene/vg124/runtime.h"

#include <cstdlib>
#include <filesystem>

void run_vg124_1062_tests() {
  namespace vg = bl::vg124;
  test("1062: listener preview uses only explicit project WAV, bus and impulse mappings", [] {
    const auto root = fs::join(test_dir(), "VolumeAudio1062");
    const auto assets = fs::join(root, "Assets");
    const auto settings = fs::join(root, "ProjectSettings");
    const auto config = fs::join(settings, "VolumeAudio.json");
    const auto wave = fs::join(assets, "rain.wav");
    const auto external = fs::join(settings, "rain.wav");
    fs::make_dirs(settings);
    fs::make_dirs(assets);
    const auto pcm = encode_wav16({0.5f, -0.5f}, 48000);
    CHECK(fs::write_file(wave, pcm) && fs::write_file(external, pcm));
    vg::AudioProject project;
    std::string why;
    CHECK(!vg::load_volume_audio(fs::join(root, "Absent"), project, why));
    CHECK(why.empty() && project.clips.empty());
    CHECK(fs::write_file(config, R"({"clips":{"rain":"Assets/rain.wav"},"buses":{"room":0.5},"reverbs":{"rain":"Assets/rain.wav"}})"));
    CHECK(vg::load_volume_audio(root, project, why));
    CHECK(project.clips.count("rain") && project.reverbs.count("rain") && project.buses.count("room"));

    Scene scene;
    vg::Member box;
    box.id = 1;
    box.owner = scene.create("Room")->id;
    vg::Group group;
    group.id = 7;
    group.members = {1};
    group.profile_keys = {"11"};
    vg::Profile sound;
    sound.id = 11;
    sound.purpose = "audio";
    sound.key = "rain";
    sound.fields["bus"] = std::string("room");
    scene.volume_groups.members = {box};
    scene.volume_groups.groups = {group};
    scene.volume_profiles.profiles = {sound};
    vg::Point listener{scene.create("Listener")->id, {}, vg::Target::Listener};
    auto mix = vg::preview_volume_audio(scene, project, listener);
    CHECK(!scene.volume_runtime);
    CHECK(mix.stereo.size() == 96000 && mix.gains.count("rain"));
    if (mix.stereo.size() >= 2) {
      CHECK(std::abs(mix.stereo[0] - .25f) < .001f);
      CHECK(std::abs(mix.stereo[1] + .25f) < .001f);
    }
    listener.position.x = 5;
    CHECK(vg::preview_volume_audio(scene, project, listener).gains.empty());
    listener.position.x = 0;
    scene.volume_profiles.profiles.front().key = "Assets/rain.wav";
    CHECK(vg::preview_volume_audio(scene, project, listener).gains.empty());

    for (const auto *bad : {
             R"({"clips":{"rain":"Assets/../ProjectSettings/rain.wav"}})",
             R"({"clips":{"rain":"ProjectSettings/rain.wav"}})",
             R"({"clips":{"rain":"Assets/rain.wav","rain":"Assets/rain.wav"}})",
             R"({"clips":{"rain":"Assets/rain.wav"},"buses":{"room":2}})",
             R"({"clips":{"rain":"Assets/rain.wav"},)",
             R"({"clips":{"rain":"Assets/rain.wav"}} trailing)"}) {
      CHECK(fs::write_file(config, bad));
      CHECK(!vg::load_volume_audio(root, project, why));
      CHECK(!why.empty() && project.clips.empty() && project.buses.empty() && project.reverbs.empty());
    }
    std::error_code ec;
    for (const auto &path : {wave, external, config, settings, assets, root})
      std::filesystem::remove(std::filesystem::u8path(path), ec);
  });

  // Opt-in device smoke uses silent PCM. Normal CI does not require a sound card.
  const char *device = std::getenv("BLENDITY_VOLUME_DEVICE_TEST");
  if (device && std::string(device) == "1") {
    test("1062: dedicated output can audition, start, pause, resume and retire", [] {
      Scene scene;
      vg::Member member;
      member.id = 1;
      member.owner = scene.create("Sound region")->id;
      vg::Group group;
      group.id = 7;
      group.members = {1};
      group.profile_keys = {"11"};
      vg::Profile sound;
      sound.id = 11;
      sound.purpose = "audio";
      sound.key = "silent";
      scene.volume_groups.members = {member};
      scene.volume_groups.groups = {group};
      scene.volume_profiles.profiles = {sound};
      vg::Point ear{scene.create("Ear")->id, {}, vg::Target::Listener};
      vg::VolumeAudioOutput output;
      auto clip = std::make_shared<AudioClip>();
      clip->stereo = {0, 0};
      output.project.clips["silent"] = clip;
      std::string why;
      CHECK(output.audition(scene, ear, why));
      if (!why.empty()) std::printf("Volume audio device: %s\n", why.c_str());
      CHECK(output.preview && output.is_open());
      output.silence();
      CHECK(!output.is_open() && !output.preview);
      vg::sample_volumes(scene, {ear}, 0);
      output.tick(scene, false);
      CHECK(output.is_open());
      output.tick(scene, true);
      CHECK(!output.is_open());
      output.tick(scene, false);
      CHECK(output.is_open());
      vg::stop_volumes(scene);
      output.tick(scene, false);
      CHECK(!output.is_open());
    });
  }

  test("1062: bounded PCM keeps stereo pairs across wrap, underrun and cancellation", [] {
    vg::VolumePcm buffer;
    const size_t n = vg::VolumePcm::frames;
    std::vector<float> fill(2 * n + 2, .5f);
    buffer.append(fill);
    CHECK(buffer.available() == 0);
    buffer.read(fill.data(), n - 1);
    CHECK(buffer.available() == n - 1);
    buffer.append({.25f, -.25f});
    float result[6]{};
    buffer.read(result, 3);
    CHECK(result[0] == .5f && result[1] == .5f && result[2] == .25f && result[3] == -.25f);
    CHECK(result[4] == 0 && result[5] == 0);
    buffer.append({1, 1});
    buffer.clear();
    buffer.read(result, 1);
    CHECK(result[0] == 0 && result[1] == 0 && buffer.available() == n);
  });
}
