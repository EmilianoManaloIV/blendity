// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/recoverywire/a126_recoverywire_jobs.h"
#include "../../../src/editor/artist126/recoverywire/a126_recoverywire_manifest.h"

namespace {
namespace recovery = bl::artist126::recoverywire;
namespace assets = bl::artist126::assets;
namespace deletion = bl::artist126::deletion;
namespace settings = bl::artist126::settings;

struct Destination {
  assets::Catalog catalog{"project", "godot", "main"};
  uint64_t epoch = 23;
  bool current = true;
  int commits = 0;
  std::deque<std::function<void()>> jobs;
  std::shared_ptr<assets::Endpoint> endpoint =
      std::make_shared<assets::Endpoint>(assets::Endpoint{
          catalog, {"project", "godot", "main", epoch, true}, [this] { return epoch; },
          [](const assets::Asset &asset) {
            return assets::Evidence{asset.engineId, asset.fingerprint, true, true};
          },
          [this](const assets::Asset &, const assets::Catalog &) { ++commits; return true; },
          [this](std::vector<assets::LayoutEntry> &occupied) {
            for (const auto &[id, asset] : catalog.entries())
              if (!asset.recoveredAt) occupied.push_back({asset.path});
            return true;
          }, {}, 0, 0});
  std::shared_ptr<const assets::Dispatch> storage =
      std::make_shared<assets::Dispatch>(assets::Dispatch{
          epoch, endpoint, [this](std::function<void()> job) {
            jobs.push_back(std::move(job));
            return true;
          }});
  ll125::SessionStatus selected{};

  Destination() {
    selected.client = 4;
    selected.binding = {"peer", "room", "session"};
    selected.offer = {true, true, "peer", {}, {{"recovery126", 1}}};
    selected.transport = selected.persistent = true;
    selected.app = "gOdOt 4.5";
  }

  recovery::Manifest manifest() {
    return {selected.client, selected.binding, endpoint->receipt, storage,
            [this] { return current; }, {}, {}};
  }

  void run_next() {
    CHECK(!jobs.empty());
    if (jobs.empty()) return;
    auto job = std::move(jobs.front());
    jobs.pop_front();
    job();
  }
};

struct ClipJob {
  struct Target { uint64_t id; };
  uint64_t root;
  std::vector<Target> targets;
};
struct ClipCache {
  std::weak_ptr<int> clip;
};
}  // namespace

void test_a126_recoverywire() {
  test("Live Link saves the project deletion policy and Recovery retention", [] {
    using deletion::Policy;
    const auto scope = settings::Scope::Project;
    settings::Store project;
    settings::Store reopened;
    CHECK(project.get(scope, "", "deletion") == "protected");
    CHECK(project.get(scope, "", "retention_days") == "7");
    const std::pair<const char *, Policy> policies[] = {
        {"protected", Policy::protected_sync},
        {"two_way", Policy::two_way},
        {"restore", Policy::automatic_restore},
    };
    for (const auto &[value, policy] : policies) {
      CHECK(project.set(scope, "", "deletion", value));
      CHECK(project.set(scope, "", "retention_days", "30"));
      CHECK(reopened.load(project.save()));
      CHECK(deletion::deletion_policy(reopened.get(scope, "", "deletion")) == policy);
      CHECK(reopened.get(scope, "", "retention_days") == "30");
    }
    CHECK(!project.set(scope, "", "retention_days", "-1"));
    CHECK(!settings::Store(true).set(scope, "", "deletion", "two_way"));
  });

  test("Recovery requires the current selected persistent sync and a negotiated capability", [] {
    Destination destination;
    const auto ready = destination.manifest();
    const auto selected = destination.selected;
    const std::string app = "GoDoT";
    auto second = selected;
    second.client++;
    second.binding.peer = "other-peer";
    second.offer.peer = "other-peer";
    second.app = "Godot 4.8";
    std::vector<ll125::SessionStatus> peers{selected, second};
    CHECK(!ready.accepts(peers, "room", app));

    peers.pop_back();
    CHECK(ready.accepts(peers, "room", app));
    CHECK(!ready.accepts(peers, "room", "Unity"));
    CHECK(!ready.accepts(peers, "other-room", app));
    CHECK(!ready.accepts(std::vector<ll125::SessionStatus>{}, "room", app));

    peers.push_back(second);
    CHECK(!ready.accepts(peers, "room", app));
    peers.back().app = "uNiTy 6000.0";
    CHECK(ready.accepts(peers, "room", app));
    peers.back() = selected;
    peers.back().client++;
    CHECK(!ready.accepts(peers, "room", app));

    const auto denied = [&](auto change) {
      auto peer = selected;
      change(peer);
      CHECK(!ready.accepts(std::vector<ll125::SessionStatus>{peer}, "room", app));
    };
    denied([](auto &peer) { peer.client++; });
    denied([](auto &peer) { peer.paused = true; });
    denied([](auto &peer) { peer.transport = false; });
    denied([](auto &peer) { peer.persistent = false; });
    denied([](auto &peer) { peer.offer = {}; });
    denied([](auto &peer) { peer.binding.session = "new-session"; });

    auto partial = ready;
    partial.inventory.complete = false;
    CHECK(!partial.accepts(std::vector<ll125::SessionStatus>{selected}, "room", app));
    auto stale = ready;
    stale.inventory.epoch--;
    CHECK(!stale.accepts(std::vector<ll125::SessionStatus>{selected}, "room", app));
    destination.current = false;
    CHECK(!ready.accepts(std::vector<ll125::SessionStatus>{selected}, "room", app));
    destination.current = true;
    destination.endpoint.reset();
    CHECK(!ready.accepts(std::vector<ll125::SessionStatus>{selected}, "room", app));
  });

  test("Managed assets run on the selected storage worker and stop after deselection or scope changes", [] {
    Destination destination;
    CHECK(destination.catalog.put({"mesh", "room", "native", "Old/Room.asset", "bytes", 1,
                                   assets::Kind::Mesh, {{"room", "door"}}, {}, 0}));
    std::vector<std::string> refusals;
    const auto refuse = [&](const std::string &line) { refusals.push_back(line); };
    auto dispatch = destination.manifest().dispatch(refuse);
    std::vector<std::string> output;
    const auto log = [&](const std::string &line) { output.push_back(line); };
    const auto command = [&](std::vector<std::string> tokens) {
      tokens.insert(tokens.begin(), {"livelink", "assets"});
      return assets::queue_command(dispatch, std::move(tokens), "14", log);
    };
    bool maintained = false;
    CHECK(assets::queue_maintenance(dispatch, 1, "14", [&](const assets::Maintenance &result) {
      maintained = result.recovery.admitted && result.expiry.admitted;
    }));
    CHECK(command({}));
    CHECK(command({"preview"}));
    CHECK(destination.jobs.size() == 3 && !maintained && output.empty() && destination.commits == 0);
    destination.run_next();
    CHECK(maintained);
    destination.run_next();
    CHECK(output.size() == 2 && output.front().find("14") != std::string::npos);
    destination.run_next();
    CHECK(destination.endpoint->preview.has_value());
    CHECK(command({"apply"}));
    dispatch.reset();
    destination.run_next();
    CHECK(destination.commits == 0);
    CHECK(!command({"apply"}));

    dispatch = destination.manifest().dispatch(refuse);
    CHECK(command({"apply"}));
    destination.endpoint->receipt.branch = "feature";
    CHECK(refusals.empty());
    destination.run_next();
    CHECK(destination.commits == 0);
    CHECK(refusals.size() == 1 && refusals.front().find("complete sync") != std::string::npos);
    destination.endpoint->receipt.branch = "main";
    CHECK(command({"preview"}));
    CHECK(command({"apply"}));
    destination.run_next();
    destination.run_next();
    const auto *asset = destination.catalog.find("mesh");
    CHECK(destination.commits == 1 && asset && asset->path == "Blendity/Meshes/Room.asset");
    if (!asset) return;

    CHECK(destination.catalog.release("mesh", {"room", "door"}));
    CHECK(destination.catalog.relocate(*destination.catalog.find("mesh"), "Room.asset", 2));
    CHECK(command({"restore", "mesh"}));
    ++destination.epoch;
    destination.run_next();
    asset = destination.catalog.find("mesh");
    CHECK(destination.commits == 1 && asset && asset->recoveredAt == 2);
    dispatch.reset();
    destination.endpoint->receipt.epoch = destination.epoch;
    // A real native reconnect issues a new dispatch and completed inventory together.
    auto renewed = std::make_shared<assets::Dispatch>(*destination.storage);
    renewed->epoch = destination.epoch;
    destination.storage = renewed;
    const auto next = destination.manifest();
    CHECK(next.accepts(std::vector<ll125::SessionStatus>{destination.selected}, "room", "Godot"));
    dispatch = next.dispatch(refuse);
    CHECK(command({"restore", "mesh"}));
    destination.run_next();
    asset = destination.catalog.find("mesh");
    CHECK(destination.commits == 2 && asset && !asset->recoveredAt);
  });

  test("A removal decision requires freshly proven event, revision and deletion policy", [] {
    using namespace deletion;
    Destination destination;
    auto manifest = destination.manifest();
    RemovalEvidence native{{"project", "main", "room", "godot", "stairs"}, 7, 43,
                           true, true, true, true, true, true, true, true};
    int queries = 0;
    std::string checkpoint;
    std::vector<Effect> effects;
    manifest.query = [&] { ++queries; return std::optional<RemovalEvidence>{native}; };
    CHECK(!manifest.removal());
    manifest.commit = [&](std::string_view bytes, const DestinationAction &action) {
      checkpoint = bytes;
      effects.push_back(action.effect);
      return true;
    };
    native.key.branch = "other";
    CHECK(!manifest.removal());
    native.key.branch = "main";
    const auto first = manifest.removal();
    CHECK(first.has_value());
    if (!first) return;
    DestinationLedger ledger;
    CHECK(ledger.observe_removal(first->key, *first, Policy::two_way, manifest.commit) == Result::applied);
    CHECK(effects == std::vector<Effect>{Effect::none});
    const auto prompt = ledger.pending(first->key, first->source_revision);
    CHECK(prompt.has_value());
    if (!prompt) return;
    const auto resolve = [&](Policy policy) {
      const auto fresh = manifest.removal();
      return fresh ? ledger.resolve(*prompt, *fresh, policy, Choice::delete_source, manifest.commit)
                   : Result::rejected;
    };
    CHECK(resolve(Policy::protected_sync) == Result::rejected);
    ++native.local_event;
    CHECK(resolve(Policy::two_way) == Result::rejected);
    --native.local_event;
    ++native.source_revision;
    CHECK(resolve(Policy::two_way) == Result::rejected);
    --native.source_revision;
    native.still_missing = false;
    CHECK(resolve(Policy::two_way) == Result::rejected);
    native.still_missing = true;
    CHECK(effects.size() == 1 && queries == 6);
    CHECK(!ledger.load(checkpoint + "corruption"));
    CHECK(ledger.save() == checkpoint);
    CHECK(resolve(Policy::two_way) == Result::applied);
    CHECK(effects.size() == 2 && effects.back() == Effect::remove_source);
    CHECK(resolve(Policy::two_way) == Result::stale);

    ++native.local_event;
    const auto next = manifest.removal();
    CHECK(next && ledger.observe_removal(next->key, *next, Policy::automatic_restore, manifest.commit) ==
                      Result::applied);
    CHECK(effects.size() == 3 && effects.back() == Effect::restore_destination);
  });

  test("Deleting a linked root or target retires active, deferred and queued clips", [] {
    ClipJob worker{10, {{5}}};
    const ClipJob *active = &worker;
    std::deque<uint64_t> order{1, 5, 7, 9, 8};
    std::unordered_map<uint64_t, ClipJob> pending{
        {1, {1, {}}}, {5, {5, {}}}, {7, {7, {{5}}}}, {8, {8, {{1}}}}};
    std::vector<ClipJob> deferred{{11, {{5}}}, {12, {{7}}}, {5, {}}, {13, {}}};
    const auto clip = std::make_shared<int>(42);
    std::unordered_map<uint64_t, ClipCache> cache;
    for (uint64_t root : {1, 5, 7, 8, 10, 11, 12, 13}) cache[root].clip = clip;
    recovery::retire_clips(5, active, order, pending, deferred, cache);
    CHECK(!active);
    CHECK((order == std::deque<uint64_t>{1, 8}));
    CHECK(pending.size() == 2 && pending.count(1) && pending.count(8));
    CHECK(deferred.size() == 2 && deferred.front().root == 12 && deferred.back().root == 13);
    for (uint64_t root : {5, 7, 10, 11}) CHECK(cache.at(root).clip.expired());
    for (uint64_t root : {1, 8, 12, 13}) CHECK(!cache.at(root).clip.expired());
    active = &worker;
    recovery::retire_clips(10, active, order, pending, deferred, cache);
    CHECK(!active);
    active = &worker;
    recovery::retire_clips(99, active, order, pending, deferred, cache);
    CHECK(active == &worker);
  });
}
