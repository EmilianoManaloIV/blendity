// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/assets/a126_assets_service.h"

void test_asset_service() {
  using namespace bl::artist126::assets;
  test("Live Link asset commands require a current destination and an approved preview", [] {
    Catalog catalog("p", "unity", "main");
    CHECK(catalog.put({"mesh1", "room", "guid1", "Old/Room.asset", "bytes", 1,
                       Kind::Mesh, {{"hall", "door"}}, {}, 0}));
    uint64_t epoch = 12;
    int writes = 0;
    auto link = std::make_shared<Endpoint>(Endpoint{
        catalog, {"p", "unity", "main", epoch, true}, [&] { return epoch; },
        [](const Asset &a) { return Evidence{a.engineId, a.fingerprint, true, true}; },
        [&](const Asset &, const Catalog &next) {
          std::string bytes;
          if (!next.save(bytes)) return false;
          ++writes;
          return true;
        },
        [&](std::vector<LayoutEntry> &files) {
          for (const auto &[id, a] : catalog.entries())
            if (!a.recoveredAt) files.push_back({a.path});
          return true;
        }, {}, 0});
    const std::weak_ptr<Endpoint> selected = link;
    auto command = [&](std::vector<std::string> args) {
      args.insert(args.begin(), {"livelink", "assets"});
      return asset_command(args, selected, "14");
    };
    std::vector<std::function<void()>> jobs;
    auto dispatcher = std::make_shared<const Dispatch>(Dispatch{epoch, link,
        [&](std::function<void()> job) { jobs.push_back(std::move(job)); return true; }});
    std::vector<std::string> rows;
    auto output = [&](const std::string &line) { rows.push_back(line); };
    bool finished = false;
    CHECK(queue_maintenance(dispatcher, 1, "14", [&](const Maintenance &report) {
      finished = report.recovery.admitted;
    }));
    CHECK(queue_command(dispatcher, {"livelink", "assets", "preview"}, "14", output));
    CHECK(!finished && rows.empty() && !link->preview && jobs.size() == 2);
    if (jobs.size() != 2) return;
    jobs[0]();
    jobs[1]();
    CHECK(finished && rows.size() == 2);
    if (rows.size() == 2) CHECK(rows[1].find("Old/Room.asset -> ") == 0);
    CHECK(queue_command(dispatcher, {"livelink", "assets", "apply"}, "14", output));
    link->receipt.epoch = ++epoch;
    if (jobs.size() == 3) jobs[2]();
    CHECK(rows.size() == 3 && writes == 0);
    dispatcher.reset();
    CHECK(!queue_command(dispatcher, {"livelink", "assets"}, "14", output));
    CHECK(command({}).find("14") != std::string::npos);
    CHECK(command({"apply"}).find("Preview") != std::string::npos);
    CHECK(command({"preview"}).find("Blendity/Meshes/Room.asset") != std::string::npos);
    ++epoch;
    CHECK(command({"apply"}).find("complete matching sync") != std::string::npos);
    link->receipt.epoch = epoch;
    command({"apply"});
    CHECK(writes == 0);
    command({"preview"});
    command({"apply"});
    CHECK(writes == 1 && catalog.find("mesh1")->path == "Blendity/Meshes/Room.asset");
    CHECK(catalog.release("mesh1", {"hall", "door"}));
    CHECK(catalog.relocate(*catalog.find("mesh1"), "Room.asset", 10));
    CHECK(command({}).find("Recovery/") != std::string::npos);
    command({"restore", "mesh1"});
    CHECK(writes == 2 && catalog.find("mesh1")->recoveredAt == 0);
    auto maintenance = finish_sync(*link, 100, "");
    CHECK(maintenance.recovery.admitted && maintenance.expiry.admitted);
    CHECK(writes == 3 && catalog.find("mesh1")->recoveredAt == 100);
    CHECK(!finish_sync(*link, 99, "1").expiry.admitted);
    CHECK(finish_sync(*link, 100 + 86400, "14").expiry.expired == 0);
    CHECK(finish_sync(*link, 100 + 86400, "1").expiry.expired == 1);
    CHECK(!catalog.find("mesh1"));
    link.reset();
    CHECK(command({"restore", "mesh1"}).find("connected") != std::string::npos);
    CHECK(writes == 4);
  });
}
