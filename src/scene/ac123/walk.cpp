// SPDX-License-Identifier: GPL-2.0-or-later
#include "walk.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <queue>
#include <tuple>

namespace bl::ac123 {
namespace {
enum class Risk { Clear, Caution, Unknown, Blocked };

Risk risk(SweepState state) {
  switch (state) {
    case SweepState::Clear: return Risk::Clear;
    case SweepState::Caution: return Risk::Caution;
    case SweepState::Blocked: return Risk::Blocked;
    default: return Risk::Unknown;
  }
}

void append_leg(std::vector<Vec3> &path, Vec3 to, bool step) {
  const Vec3 from = path.back();
  if (step && from.y != to.y && (from.x != to.x || from.z != to.z)) {
    Vec3 lift = from.y < to.y ? from : to;
    lift.y = std::max(from.y, to.y);
    path.push_back(lift);
  }
  path.push_back(to);
}

struct Visit {
  Risk worst = Risk::Blocked;
  uint32_t parent = 0;
  bool step = false;
};

using Links = std::vector<std::vector<WalkLink>>;

// A path inherits its worst sweep. Explore uncertain links last so we can
// distinguish an inconclusive connection from a proven cut in a complete map.
std::vector<Visit> explore(const std::vector<Part> &obstacles, const WalkGraph &graph,
                           const Links &links, const SweepProfile &profile, uint32_t start,
                           Risk initial) {
  using Entry = std::tuple<Risk, uint32_t, uint32_t>;
  std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> pending;
  std::vector<Visit> visits(graph.feet.size());
  visits[start] = {initial, start, false};
  pending.emplace(initial, 0, start);
  std::vector<Vec3> leg;
  while (!pending.empty()) {
    const auto [worst, depth, node] = pending.top();
    pending.pop();
    if (worst != visits[node].worst) continue;
    for (const WalkLink &link : links[node]) {
      Visit &next = visits[link.to];
      if (next.worst <= worst) continue;
      leg.assign(1, graph.feet[node]);
      append_leg(leg, graph.feet[link.to], link.step);
      const Risk candidate = std::max(worst, risk(sweep_route(obstacles, leg, profile).state));
      if (candidate >= next.worst) continue;
      next = {candidate, node, link.step};
      pending.emplace(candidate, depth + 1, link.to);
    }
  }
  return visits;
}
}  // namespace

WalkResult walk_route(const std::vector<Part> &obstacles, const WalkGraph &graph,
                      uint32_t start, uint32_t goal, const SweepProfile &profile) {
  const auto &feet = graph.feet;
  if (feet.size() > 4096 || graph.links.size() > 16384 ||
      start >= feet.size() || goal >= feet.size()) return {};
  for (Vec3 p : feet)
    if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return {};
  Links links(feet.size());
  for (const WalkLink &link : graph.links) {
    if (link.from >= feet.size() || link.to >= feet.size()) return {};
    links[link.from].push_back(link);
    links[link.to].push_back({link.to, link.from, link.step});
  }

  WalkResult result;
  const auto first = sweep_route(obstacles, {feet[start]}, profile);
  const auto last = sweep_route(obstacles, {feet[goal]}, profile);
  if (first.state == SweepState::Blocked || first.state == SweepState::Unknown) {
    result.sweep = first.state == SweepState::Unknown && last.state == SweepState::Blocked ? last : first;
    result.state = result.sweep.state;
    return result;
  }

  const auto visits = explore(obstacles, graph, links, profile, start, risk(first.state));
  for (uint32_t i = 0; i < visits.size(); ++i)
    if (visits[i].worst <= Risk::Caution) result.reachable.push_back(i);
  if (risk(last.state) >= Risk::Unknown) {
    result.sweep = last;
    result.state = last.state;
    return result;
  }
  if (visits[goal].worst >= Risk::Unknown) {
    if (graph.complete && visits[goal].worst == Risk::Blocked) result.state = SweepState::Blocked;
    return result;
  }

  std::vector<uint32_t> reverse;
  for (uint32_t i = goal; i != start; i = visits[i].parent) reverse.push_back(i);
  result.path.push_back(feet[start]);
  for (auto it = reverse.rbegin(); it != reverse.rend(); ++it)
    append_leg(result.path, feet[*it], visits[*it].step);
  result.sweep = sweep_route(obstacles, result.path, profile);
  result.state = result.sweep.state;
  if (risk(result.state) >= Risk::Unknown) {
    // A failed replay invalidates this witness without ruling out other paths.
    result.path.clear();
    result.state = SweepState::Unknown;
  }
  return result;
}
}  // namespace bl::ac123
