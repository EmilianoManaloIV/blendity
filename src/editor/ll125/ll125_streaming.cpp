// SPDX-License-Identifier: GPL-2.0-or-later
#include "ll125_streaming.h"
#include <utility>

namespace bl::ll125::streaming {
Id cell_id(int x, int z) {
  if (x < -1000000 || x > 1000000 || z < -1000000 || z > 1000000) return 0;
  return (Id(x + 1000001) << 32) + Id(z + 1000002);
}

bool cell_coordinates(Id id, int &x, int &z) {
  const Id hi = id >> 32, lo = id & 0xffffffffu;
  if (!hi || hi > 2000001 || lo < 2 || lo > 2000002) return false;
  x = int(hi) - 1000001;
  z = int(lo) - 1000002;
  return true;
}

namespace {

// Bound work as well as unique outputs when many scopes repeat the same refs.
constexpr std::size_t limit = 65535;
struct Builder {
  const Catalog &catalog;
  std::map<Ref, Id> &versions;
  std::vector<Ref> &order;
  std::size_t remaining = 16 * limit;

  struct Frame {
    Ref ref;
    const Node *node;
    std::size_t index;
  };

  // Zero marks an unfinished ancestor. Iteration avoids stack overflow on
  // imported hierarchies and preserves prerequisite order for teardown.
  bool include(Ref root) {
    std::vector<Frame> stack;
    Ref ref = root;
    for (;;) {
      if (!remaining || !ref.id || ref.kind > cells::Resource::Profile) return false;
      --remaining;
      auto [entry, fresh] = versions.emplace(ref, 0);
      if (!fresh && !entry->second) return false;
      if (fresh) {
        auto it = catalog.nodes.find(ref);
        if (versions.size() > limit || it == catalog.nodes.end() || !it->second.revision)
          return false;
        stack.push_back({ref, &it->second, 0});
      }
      while (!stack.empty()) {
        Frame &frame = stack.back();
        const auto &deps = frame.node->prerequisites;
        if (frame.index < deps.size()) {
          ref = deps[frame.index++];
          break;
        }
        versions.at(frame.ref) = frame.node->revision;
        order.push_back(frame.ref);
        stack.pop_back();
      }
      if (stack.empty()) return true;
    }
  }

  bool scope(cells::Kind kind, Id id) {
    auto it = catalog.members.find({kind, id});
    if (!id || it == catalog.members.end() || it->second.size() > limit) return false;
    for (Ref ref : it->second)
      if (!include(ref)) return false;
    return true;
  }

  bool expand(const std::set<Id> &from, std::set<Id> &into,
              const std::set<Id> *retain = nullptr) {
    for (Id id : from) {
      auto it = catalog.neighbors.find(id);
      if (it == catalog.neighbors.end()) continue;
      if (it->second.size() > remaining) return false;
      remaining -= it->second.size();
      for (Id adjacent : it->second) {
        if (retain && !retain->count(adjacent)) continue;
        into.insert(adjacent);
        if (into.size() > limit) return false;
      }
    }
    return true;
  }

  bool world(const std::vector<Id> &ids, const std::set<Id> &previous,
             std::set<Id> &target) {
    std::set<Id> focus(ids.begin(), ids.end()), near_cells, held;
    if (!expand(focus, near_cells) || !expand(near_cells, held, &previous)) return false;
    // Keep focus first even when a prefetched neighbor has a lower ID.
    for (const auto *ring : {&focus, &near_cells, &held}) {
      for (Id id : *ring) {
        if (!target.insert(id).second) continue;
        if (target.size() > limit || !scope(cells::Kind::Cell, id)) return false;
      }
    }
    return true;
  }

  bool collect(const Request &request, const std::set<Id> &previous, std::set<Id> &target) {
    if (request.ids.size() > limit) return false;
    if (request.mode == Mode::Cells) return world(request.ids, previous, target);
    if (request.mode == Mode::Selected || request.mode == Mode::Visible) {
      for (Id id : request.ids)
        if (!include({cells::Resource::Object, id})) return false;
      return true;
    }
    if (request.mode != Mode::Room && request.mode != Mode::Collection) return false;
    auto kind = request.mode == Mode::Room ? cells::Kind::Room : cells::Kind::Collection;
    std::set<Id> unique(request.ids.begin(), request.ids.end());
    for (Id id : unique)
      if (!scope(kind, id)) return false;
    return true;
  }
};

} // namespace

bool Scheduler::stage(const Catalog &catalog, const Request &request, Id serial) {
  if (next_ || serial <= last_) return false;
  Batch batch;
  auto &view = batch.view;
  Builder builder{catalog, view.versions, view.order};
  if (!builder.collect(request, current_.cells, view.cells)) return false;
  for (Ref ref : view.order) {
    auto old = current_.versions.find(ref);
    Id version = view.versions.at(ref);
    if (old != current_.versions.end() && version < old->second) return false;
    if (old == current_.versions.end() || version != old->second)
      batch.plan.upsert.push_back(ref);
  }
  for (auto it = current_.order.rbegin(); it != current_.order.rend(); ++it)
    if (!view.versions.count(*it)) batch.plan.retire.push_back(*it);
  batch.plan.cells = view.cells;
  batch.plan.serial = serial;
  next_ = std::move(batch);
  last_ = serial;
  return true;
}

bool Scheduler::commit(Id serial) {
  if (!next_ || next_->plan.serial != serial) return false;
  current_ = std::move(next_->view);
  next_.reset();
  return true;
}

bool Scheduler::cancel(Id serial) {
  if (!next_ || next_->plan.serial != serial) return false;
  next_.reset();
  return true;
}

} // namespace bl::ll125::streaming
