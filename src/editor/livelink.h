// SPDX-License-Identifier: GPL-2.0-or-later
// Live Link (task 0172, ADR 0055): the scene sent as it changes to other programs on this computer - Blender, Unity,
// Godot, Unreal through their bridges - over a local TCP connection, one way. The protocol, blendity-livelink/1, is
// in docs/LIVELINK.md: lines of JSON, meshes as glTF binaries, in glTF's axes (right-handed, Y up, metres).
//
// Each frame, tick() compares the scene with what the clients were last sent and sends the difference: a moved
// object as one `transform`, a posed rig as one `pose`, vertices that moved (a drag in Edit Mode, skinning, a
// deformer) as one `deform`, new faces as a whole `mesh` (a glTF binary built on a worker thread, so a big mesh never
// stalls the frame), materials, lights and cameras as they change. A new client first gets the whole scene.
#pragma once
#include "artist126/identity/a126_identity.h"
#include "artist126/settings/a126_settings_store.h"
#include "artist126/mesh/a126_mesh_updates.h"

#include "../core/net_server.h"
#include "../core/history_failure.h"
#include "../core/history_restore.h"
#include "artist126/transport/a126_transport.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <map>
#include <string>
#include <vector>

namespace bl {
namespace ui { class Context; struct Layout; }
namespace ll125 { class Sessions; }
namespace export_session { struct Session; }
namespace artist126::material { struct EffectRevision; }
struct LightingData;

class Scene;

namespace livelink {

constexpr const char *kProtocol = "blendity-livelink/1";
constexpr int kDefaultPort = 40100;

struct Stats {
  uint64_t syncs = 0, objects = 0, transforms = 0, poses = 0, meshes = 0, deforms = 0, materials = 0, lights = 0,
           cameras = 0, deletes = 0;
  uint64_t worlds = 0, renders = 0, filters = 0;  // (round 376: the world, the render's look, a camera's filters)
  std::string texture_description;
  uint64_t texture_file = 0, texture_frames = 0, texture_gpu = 0;
  uint64_t textures = 0, textures_same = 0;       // (round 377: images sent; looked at again but their pixels the same)
  uint64_t rigs = 0, weights = 0;                 // (round 378: skinned / keyed meshes sent with their skin; shape weights)
  uint64_t clips = 0, clips_too_big = 0;          // (round 379: clips baked and sent; over the size cap, not sent)
  uint64_t colliders = 0, lods = 0;               // (round 380: collider and LOD Group messages)
  uint64_t light_volumes = 0;                     // (round 397: VRC Light Volume messages)
  uint64_t light_volume_bakes = 0;                // (round 398: their bakes)
  uint64_t volume_sets = 0, volume_retirements = 0; // Queued per connection, no receiver ack.
  uint64_t volume_peers = 0, volume_pending = 0; // Current peers and pending group/peer pairs.
  uint64_t avatars = 0;                           // (round 381: avatar messages)
  uint64_t ticks = 0;          // ticks that compared the scene (at most 60 a second, none without a client)
  double tick_ms = 0;          // the last one's time on the main thread
  double tick_ms_max = 0;
  double tick_ms_total = 0;    // over every comparison
  double mesh_encode_ms = 0;   // the worker's time building glTF binaries, in all
};

}  // namespace livelink
struct LightVolumeSH;  // (render/light_volume_bake.h)
namespace livelink {

class Link {
 public:
  const artist126::identity::Scope &instance_scope() const;
  // Allocate once on the editor thread for each scoped change. Headers contain
  // trusted revision126 JSON. current() rechecks dependencies before delivery.
  struct Stamp {
    uint64_t revision = 0;
    std::string preview, final;
    std::function<bool()> current;
    bool exact_only = false;  // Shared maps use a local ordering ticket, never a fabricated owner.
  };
  using Reserve = std::function<Stamp(artist126::transport::Key)>;
  void transport_scope(Reserve reserve);
  std::vector<std::string> texture_results(const std::string &path, bool data, uint64_t revision) const;
  std::string enable_pairing();
  void catalog_context(uint64_t change, const std::string &days);
  void allow_references(bool enabled);
  void saved_revision(std::unique_ptr<Scene> scene, uint64_t identity);
  bool use_saved_scene(const std::string &root, const Scene &live, uint64_t identity, bool clean);
  bool saved_view(const Scene &view) const;
  void include_autosaves(bool enabled);
  bool receiving_references() const;
  bool references_busy() const;
  bool has_pending_work() const;
  bool draw_references(ui::Context &u, ui::Layout &layout, Scene &scene, bool &saved);
  bool take_reference_change();
  bool reference_command(Scene &scene, const std::vector<std::string> &args, bool &changed);
  struct Request {
    uint64_t epoch = 0, owner = 0, event = 0;
    std::string destination;
  };
  Request catalog(int client, const std::string &session, uint64_t change) const;
  bool resolve(int client, const std::string &session, uint64_t generation, uint64_t change,
               const Request &request, bool remove);
  std::string root_scope(const std::string &project, const std::string &path,
                         const std::string &scene, uint64_t generation) const;
  bool record_roots(uint64_t generation, const std::vector<uint64_t> &ids, bool restore);
  void destination_policy(const std::string &policy);
  bool texture_settings(const artist126::settings::Store &settings, uint64_t revision, bool readable,
                        std::string_view raw_project = {});
  void history_engine_cache(const std::string &absolute_dedicated_directory);
  void revision_context(const std::string &storage, const std::string &project, const std::string &file,
                        const std::string &scene, uint64_t generation);
  void transport_edit(uint64_t active, bool dragging, artist126::transport::Profile profile,
                      artist126::transport::MeshMode mode, artist126::transport::Budget custom = {});
  Link();
  ~Link();
  Link(const Link &) = delete;
  Link &operator=(const Link &) = delete;

  bool start(int port, std::string *error = nullptr);  // 0: a free port (port() says which)
  void stop();
  bool running() const;
  struct TexturePrompt {
    uint64_t id;
    std::string warning;
  };
  std::optional<TexturePrompt> texture_prompt() const;
  bool texture_answer(uint64_t id, bool accept);
  bool review_mesh(Scene &scene, uint64_t owner, const LinkHistoryEntry &entry, RestoreChoice choice,
                       const std::string &scene_digest);
  const std::string &restore_status() const;
  bool restoring_mesh() const;
  bool reviewing_mesh() const;
  void resume_mesh();
  bool take_mesh_restore();
  std::optional<BackupResult> history_prompt() const;
  void history_answer(const BackupResult &shown, BackupChoice choice);
  void lighting_policy_changed();
  int port() const;
  int clients() const;
  bool take_activity();
  /* The connected clients by the `app` (and `bridge`) of their hello line - {"t":"client","app":"Unity 6000.0",
   * "bridge":"1.1"} - or "a client" when they sent none (task 0274). */
  std::vector<std::string> client_names() const;

  /* Once a frame, on the main thread: new clients get the whole scene, every client what changed since the last
   * comparison (at most every 1/60 s). Nothing at all happens while no client is connected. */
  void tick(Scene &scene, bool playing, double now_s, const LightingData *lighting = nullptr,
            uint64_t scene_identity = 0, const std::string &scene_token = {},
            artist126::mesh::Event mesh_event = artist126::mesh::Event::Edit,
            const std::function<bool(uint64_t)> &allow_atlas = {});
  // Main thread. Persistent bindings require an explicit 1064 scene token above.
  void set_material_policy(std::function<std::string(const std::string &)> lookup);
  void material_policy_changed();
  bool material_prompt(const std::string &id, artist126::material::EffectRevision &shown, int answer = 0);
  ll125::Sessions &sessions();
  bool recovery_ready(int client, uint64_t generation, const std::string &scene,
                      const std::string &project, const std::string &branch) const;
  bool restore_linked(int client, const std::string &session, uint64_t generation, uint64_t owner);
  void note_surface_paint(const std::string &asset, double now_s);

  /* Round 398: the scene's Light Volume bakes (Blendity's, by object id) and their generation - a new number when they
   * change; a volume with Bake in Blendity on sends its bake when the generation moves. Not owned. */
  void set_light_volume_bakes(const std::map<uint64_t, LightVolumeSH> *bakes, uint64_t generation);

  const Stats &stats() const;
  net::Server::Stats net_stats() const;
  /* Tests: compare every tick (0) instead of at most 60 times a second; wait for the mesh worker to finish. */
  const export_session::Session *texture_settings_for_test(uint64_t &revision) const;
  // Simulate a hello arriving between the first negotiation and capability reads.
  void delay_next_hello_for_test();
  void set_interval_for_test(double seconds);
  void immediate_transport_for_test();
  void stage_maps(Scene &scene);
  void refresh_reference_filters();
  void saved_lighting(std::unique_ptr<LightingData>, std::map<uint64_t,LightVolumeSH>, uint64_t);
  void wait_meshes_for_test();
  void pause_meshes_for_test(bool paused);
  size_t queued_meshes_for_test() const;
  bool capture_meshes_idle() const;  // Diagnostic snapshot, editor thread.

  // Frozen diagnostic only. Resolve an already sent single default slot without allocating a key.
  int capture_default_slot(uint64_t owner, uint64_t &stamp) const;

  struct Impl;

 private:
  std::unique_ptr<Impl> d_;
};

}  // namespace livelink
class Scene;
class GameObject;
namespace livelink {
/* Round 402 (tests): the avatar's VRChat components' Live Link message for an object. */
std::string avatar_components_message_for_test(const Scene &scene, const GameObject &g);
}  // namespace livelink

}  // namespace bl
