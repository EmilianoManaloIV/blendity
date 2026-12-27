// SPDX-License-Identifier: GPL-2.0-or-later
// Only included by the headless application entry point.
#pragma once
#include "../editor/editor.h"
#include "mansion_materials.h"
#include "../editor/ll125/ll125_session.h"
#include "../editor/ll125/mansion_sender.h"
#include "../core/net.h"
#include "../../tools/ll125/visual/transaction/transaction.h"
#include <chrono>
#include <thread>

namespace bl::mansion {
using transaction::Record;
using Clock = std::chrono::steady_clock;

inline std::string environment(const char *name) {
  const char *value = std::getenv(name);
  return value ? value : "";
}

inline std::string static_bake(Scene &scene, const LightingData &data, int tick) {
  require(scene.objects().size() == 4 && scene.sequence.empty() && !scene.director &&
          scene.environment.mode == 0 && scene.active_camera == 12 && scene.lighting.baked_gi &&
          data.entries.size() == 2, "unsupported Mansion setup");
  for (auto id : {10, 11, 12, 999991}) {
    auto *g = scene.find(id);
    require(g && g->active && !g->parent, "missing active root");
    for (const auto &c : g->components) require(c->enabled, "disabled component");
    if (id == 999991) require(g->components.size() == 1 && g->light(), "wrong lamp");
    else if (id == 12)
      require(g->components.size() == 1 && g->camera() && !g->camera()->dof &&
              g->name == "Gallery_mansion_" + std::to_string(tick) + "_Mono", "wrong camera");
    else
      require(g->components.size() == 3 && g->mesh_filter() && g->mesh_filter()->mesh &&
              g->mesh_renderer() && g->mesh_renderer()->materials.empty() &&
              g->get<ColliderComponent>(), "unsupported mesh or time consumer");
  }
  std::string bake;
  for (auto id : {10, 11}) {
    auto &g = *scene.find(id);
    const auto *mesh = g.evaluated_mesh(0);
    const auto &entry = data.entries.at(id);
    const auto &page = data.pages.at(entry.page);
    require(mesh && mesh->positions.size() == (id == 10 ? 80u : 72u) &&
            !page.texels.empty() && !entry.tri_uv.empty(), "missing bake inputs");
    const bool bound = lightmap_content_hash(*mesh, g.world_matrix()) == entry.hash;
    require(bound == (id == 11 || tick == 0), "wrong stale or retained owner");
    bake += std::to_string(entry.hash) + "/" + std::to_string(data.link_page(entry.page)) +
            "/" + std::to_string(data.link_uv(id)) + ";";
  }
  return bake;
}

inline void edit_wall(Scene &scene) {
  auto &mesh = scene.find(10)->mesh_filter()->mesh;
  mesh_make_mutable(mesh);
  for (int i = 16; i < 24; ++i) {
    auto &x = mesh->positions.at(i).x;
    require(x == 0 || x == -0.25f, "unexpected wall vertices");
    x -= 0.25f;
  }
  mesh->touch();
  scene.find(12)->name = "Gallery_mansion_66_Mono";
}

inline std::string digest(const Path &path) {
  require(disk::is_regular_file(disk::symlink_status(path)) && disk::file_size(path), "missing image");
  auto hash = net::sha256_file(path.u8string());
  require(hash.size() == 64, "image read failed");
  return hash;
}

inline void verify_images(const Path &folder, const Record &r, bool sender) {
  require(digest(folder / (sender ? "reference.png" : "receiver.png")) ==
              std::get<std::string>(r.at("display_sha256")) &&
          digest(folder / (sender ? "reference.exr" : "receiver.linear.rgb")) ==
              std::get<std::string>(r.at("linear_sha256")), "image hash mismatch");
}

struct Shot {
  Path folder;
  Clock::time_point deadline = Clock::now() + std::chrono::seconds(180);
  Record prepare;

  void check() const {
    require(Clock::now() < deadline, "capture timeout");
    transaction::check_folder(folder.parent_path());
    transaction::check_folder(folder.parent_path() / "0");
    transaction::check_folder(folder.parent_path() / "66");
  }
  Path file(const std::string &phase) const { return folder / (phase + ".json"); }
  void absent(const std::string &phase) const {
    require(!disk::exists(disk::symlink_status(file(phase))), "premature receipt");
  }
  void write(const std::string &phase, const Record &record) const {
    check();
    require(transaction::valid(record, phase, prepare), "invalid sender record");
    publish(file(phase), transaction::encode(record));
  }
  template<class Poll>
  Record wait(const std::string &phase, Poll poll) const {
    while (!disk::exists(disk::symlink_status(file(phase)))) {
      check();
      poll();
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    check();
    poll();
    auto r = transaction::read(file(phase));
    require(transaction::valid(r, phase, prepare), "invalid receiver record");
    return r;
  }
};

// Only pump Live Link until the send boundary. During freeze the socket worker
// remains connected but no input, editor updates or remote edits are dispatched.
inline Boundary observe(livelink::Link &link, bool settling) {
  auto n = link.net_stats();
  require(link.running() && n.accepted <= 1 && !n.dropped &&
          (!n.accepted || link.clients() == 1), "connection lost or replaced");
  auto peers = link.sessions().status();
  if (settling && (peers.empty() || peers.front().binding.session.empty())) return {};
  require(peers.size() == 1 && n.accepted == 1, "missing session");
  const auto &p = peers.front();
  require(!p.paused && !p.rejected && ll125::check(p.offer, "unity_urp", 1).supported &&
          ll125::check(p.offer, "ack", 1).supported, "unsupported or rejected peer");
  if (n.queued_bytes || n.inbound_bytes || !link.capture_meshes_idle() || p.pending || p.depth || !p.applied) {
    require(settling, "traffic during freeze");
    return {};
  }
  return {p.binding.session, {}, {}, n.messages, p.applied};
}
}  // namespace bl::mansion

namespace bl {
inline bool Editor::capture_mansion(const std::string &directory) {
  using namespace mansion;
  Path folder;
  const auto old_time = play_time_, old_frame = anim_.frame;
  bool success = false;
  try {
    const auto root = disk::u8path(directory);
    const auto project = disk::u8path(environment("BLENDITY_PROJECT"));
    require(headless_ && scene_ && livelink_ && !playing_ && !anim_.playing && !anim_.preview &&
            !seqr_.playing && !file_jobs_running() && !rendering_ && !lighting_from_unity_ &&
            disk::equivalent(project, disk::u8path(project_root_)), "not an idle scratch editor");
    check_root(project, root);
    folder = root / "0";
    const auto first = environment("BLENDITY_REFERENCE_ID"), next = environment("BLENDITY_REFERENCE_ID_66");
    require(nonce(first) && nonce(next) && first != next &&
            environment("BLENDITY_REFERENCE_SAMPLING") == "center-v1", "bad reference options");
    const auto &settings = scene_->render;
    require(settings.engine == 1 && !settings.device && settings.samples == 1 &&
            settings.width == 1920 && settings.height == 1080 && settings.percent == 100 &&
            !settings.denoise && !settings.path_guiding && !settings.transparent &&
            !settings.view_transform && settings.exposure == 0, "unsupported render settings");
    auto &link = *livelink_;
    link.set_interval_for_test(0);
    const auto bake = static_bake(*scene_, lighting_data_, 0);
    std::array<transaction::Shot, 2> accepted;
    Boundary previous{};
    for (int tick : {0, 66}) {
      folder = root / std::to_string(tick);
      Shot shot{folder, Clock::now() + std::chrono::seconds(180), {}};
      if (tick) {
        edit_wall(*scene_);
        mark_changed("Mansion west wall");
      }
      mansion_reference_id_ = tick ? next : first;
      anim_.frame = float(tick);
      play_time_ = anim_.frame / 60.0f;
      auto scene_state = [&] {
        require(anim_.frame == tick && play_time_ == tick / 60.0f && !playing_ &&
                static_bake(*scene_, lighting_data_, tick) == bake, "clock or bake drift");
        const auto text = save_scene_text(*scene_);
        require(!text.empty(), "unserializable scene");
        return net::sha256(text);
      };
      const auto revision = scene_state();
      Boundary frozen{};
      for (;;) {
        shot.check();
        livelink_tick();
        auto live = observe(link, true);
        const auto &stats = link.stats();
        if (stats.meshes + stats.deforms >= (tick ? 3u : 2u) && live.matches(frozen)) break;
        frozen = live;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
      }
      std::string material_text;
      auto state = [&] {
        auto live = observe(link, false);
        live.revision = scene_state();
        live.state = net::sha256(live.revision + bake + std::to_string(anim_.frame) +
                                 "/" + std::to_string(play_time_) + "/" + std::to_string(notice_revision_));
        material_text = sender_materials(*scene_, link, mansion_reference_id_, live.state);
        live.state = net::sha256(material_text);
        return live;
      };
      const auto before = state();
      require(before.revision == revision && before.messages == frozen.messages &&
              (!tick || before.follows(previous)), "changed before prepare");
      auto poll = [&] {
        shot.check();
        const auto live = observe(link, false);
        require(live.session == before.session && live.messages == before.messages &&
                live.applied == before.applied, "live boundary changed");
      };
      auto recheck = [&] {
        poll();
        auto after = state();
        require(before.matches(after), "scene changed during capture");
        return after.state;
      };
      shot.prepare = {{"version", int64_t(1)}, {"capture_id", mansion_reference_id_},
                      {"scene", "mansion"}, {"revision", revision}, {"session", before.session},
                      {"sequence", int64_t(before.messages)}, {"camera", std::to_string(scene_->active_camera)},
                      {"tick", int64_t(tick)}, {"rate_num", int64_t(60)}, {"rate_den", int64_t(1)},
                      {"time_us", int64_t(std::llround(play_time_ * 1000000.0))},
                      {"eye", "Mono"}, {"policy", "center1-ev0-v1"}};
      shot.absent("ready");
      shot.write("prepare", shot.prepare);
      shot.wait("ready", poll);
      recheck();
      shot.absent("receiver");
      shot.absent("ack");
      shot.write("capture", shot.prepare);
      completed_reference_.clear();
      start_final_render(false, false);
      while (rendering_) {
        poll();
        step_final_render();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
      }
      const auto observed = check_render(completed_reference_, mansion_reference_id_, tick);
      Record sender = shot.prepare;
      sender["state_before"] = before.state;
      for (bool linear : {false, true}) {
        recheck();
        const auto output = folder / (linear ? "reference.exr" : "reference.png");
        require(!disk::exists(disk::symlink_status(output)), "existing image");
        std::string saved;
        save_render(output.u8string(), &saved);
        require(saved.size() == 64 && saved == digest(output), "reference save failed");
        sender[linear ? "linear_sha256" : "display_sha256"] = saved;
      }
      sender["state_after"] = recheck();
      // The only time input on this static path is the render job clock.
      // Dynamic components and camera filters are excluded above.
      sender["evaluated_tick"] = int64_t(observed["animation_frame"].number());
      sender["shader_time_us"] = int64_t(std::llround(observed["play_time_s"].number() * 1000000.0));
      const auto &sampling = observed["sampling"];
      sender["samples"] = int64_t(sampling["samples"].number());
      sender["algorithm"] = sampling["algorithm"].str;
      sender["seed"] = int64_t(sampling["seed"].number());
      sender["exposure_ev"] = int64_t(observed["exposure_ev"].number());
      sender["view"] = observed["view"].str + "-sRGB";
      publish(folder / "sender-materials.txt", material_text);
      shot.write("sender", sender);
      auto receiver = shot.wait("receiver", poll);
      verify_images(folder, sender, true);
      verify_images(folder, receiver, false);
      recheck();
      shot.absent("ack");
      shot.write("complete", shot.prepare);
      shot.wait("ack", poll);
      auto records = transaction::validate_shot(folder);
      require(records.at("sender") == sender && records.at("receiver") == receiver, "changed receipt");
      recheck();
      verify_images(folder, sender, true);
      verify_images(folder, receiver, false);
      accepted[tick ? 1 : 0] = std::move(records);
      recheck();
      previous = before;
    }
    verify_images(root / "0", accepted[0].at("sender"), true);
    verify_images(root / "0", accepted[0].at("receiver"), false);
    require(transaction::validate_run(root) == accepted && link.clients() == 1, "changed paired evidence");
    success = true;
  }
  catch (const std::exception &e) {
    std::fprintf(stderr, "Mansion capture failed: %s\n", e.what());
    if (!folder.empty()) {
      try { publish(folder / "sender.abort", "aborted"); }
      catch (const std::exception &) { std::fprintf(stderr, "Could not publish abort\n"); }
    }
  }
  mansion_reference_id_.clear();
  play_time_ = old_time;
  anim_.frame = old_frame;
  return success;
}
}  // namespace bl
