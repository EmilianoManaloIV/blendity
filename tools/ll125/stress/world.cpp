// SPDX-License-Identifier: GPL-2.0-or-later
#include "editor/ll125/ll125_streaming.h"
#include <iostream>
#include <stdexcept>

namespace {
using namespace bl::ll125::streaming;
using bl::ll125::cells::Kind;
using bl::ll125::cells::Resource;
constexpr Ref mesh{Resource::Asset, 1};
constexpr Ref shadow{Resource::Object, 1001};

void check(bool ok, const char *message) {
  if (!ok) throw std::runtime_error(message);
}

Ref prop(Id cell) { return {Resource::Object, (cell - 1) % 1000 + 1}; }
Ref sensor(Id cell) { return {Resource::Sensor, cell}; }

struct World {
  Catalog catalog;
  std::vector<Id> all;
  World() {
    catalog.nodes[mesh] = {1, {}};
    catalog.nodes[shadow] = {1, {}};
    for (Id i = 1; i <= 10000; ++i) {
      all.push_back(i);
      catalog.nodes[prop(i)] = {1, {mesh, shadow}};
      catalog.nodes[sensor(i)] = {1, {}};
      catalog.members[{Kind::Cell, i}] = {prop(i), sensor(i)};
      if (i > 1) catalog.neighbors[i].push_back(i - 1);
      if (i < 10000) catalog.neighbors[i].push_back(i + 1);
    }
  }
};

struct Peer {
  Scheduler scheduler;
  std::set<Ref> installed;
  Id serial = 0;

  void begin(const World &world, const std::vector<Id> &ids) {
    check(scheduler.stage(world.catalog, {Mode::Cells, ids}, ++serial), "stage");
  }

  void apply(const World &world, const std::vector<Id> &ids, const std::set<Id> &expected) {
    begin(world, ids);
    const Plan *plan = scheduler.pending();
    check(plan && plan->serial == serial && plan->cells == expected, "wrong neighborhood");
    for (Ref ref : plan->upsert) {
      if (ref.kind == Resource::Object && ref.id <= 1000)
        check(installed.count(mesh) && installed.count(shadow), "missing dependency");
      check(installed.insert(ref).second, "duplicate unchanged resource");
    }
    for (Ref ref : plan->retire) check(installed.erase(ref) == 1, "unknown retirement");
    check(scheduler.commit(serial) && !scheduler.pending(), "stuck transaction");
    check(scheduler.resident() == installed.size(), "resident mismatch");
    std::set<Ref> wanted;
    if (!expected.empty()) wanted = {mesh, shadow};
    for (Id cell : expected) {
      wanted.insert(prop(cell));
      wanted.insert(sensor(cell));
    }
    check(installed.size() == wanted.size(), "retained resource count");
    for (Ref ref : wanted) check(installed.count(ref), "wrong resource identity");
  }
};

void exercise(const World &world, unsigned clients) {
  std::vector<Peer> peers(clients);
  const std::set<Id> all(world.all.begin(), world.all.end());
  Peer &slow = peers.back();
  slow.begin(world, world.all);
  check(!slow.scheduler.stage(world.catalog, {Mode::Cells, {}}, 2), "pending overwritten");
  for (unsigned i = 0; i + 1 < clients; ++i) peers[i].apply(world, world.all, all);
  check(slow.scheduler.cancel(1) && !slow.scheduler.commit(1) &&
        !slow.scheduler.pending() && !slow.scheduler.resident(), "late acknowledgement");
  slow.apply(world, world.all, all);
  for (Peer &peer : peers) {
    peer.apply(world, world.all, all);
    peer.apply(world, {}, {});
    for (Id i = 0; i < 100; ++i) {
      Id c = 100 * i + 2;
      peer.apply(world, {c}, {c-1, c, c+1});
      peer.apply(world, {c+1}, {c-1, c, c+1, c+2});
      peer.apply(world, {10000}, {9999, 10000});
      peer.apply(world, {}, {});
    }
    peer.apply(world, {1}, {1, 2});
    peer = Peer{};
    peer.apply(world, {1}, {1, 2});
    peer.apply(world, {}, {});
  }
  std::cout << clients << " peers passed scheduler checks, 100 unload cycles each\n";
}
} // namespace

int main() {
  try {
    const World world;
    exercise(world, 1);
    exercise(world, 4);
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
