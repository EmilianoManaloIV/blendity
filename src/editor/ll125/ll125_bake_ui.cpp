// SPDX-License-Identifier: GPL-2.0-or-later
#include "ll125_bake_ui.h"
#include "../ui.h"

namespace bl::ll125 {
namespace {
const char *route_name(BakeRoute route) {
  switch (route) {
    case BakeRoute::Keep: return "Keep existing";
    case BakeRoute::Lights: return "Live lights";
    case BakeRoute::Import: return "Import atlas";
    case BakeRoute::Source: return "Blendity bake";
    case BakeRoute::Destination: return "Destination bake";
  }
  return "Unavailable";
}

const char *phase_name(BakePhase phase) {
  switch (phase) {
    case BakePhase::Idle: return "Idle";
    case BakePhase::Running: return "Running";
    case BakePhase::Validating: return "Validating";
    case BakePhase::Staged: return "Staged";
    case BakePhase::Complete: return "Complete";
    case BakePhase::Cancelled: return "Cancelled";
    case BakePhase::TimedOut: return "Timed out";
    case BakePhase::Disconnected: return "Disconnected";
    case BakePhase::Obsolete: return "Obsolete";
    case BakePhase::Failed: return "Failed";
  }
  return "Unavailable";
}

bool identified(const BakeUiRoom &room) {
  return !room.owner.empty() && !room.scope.empty();
}
}  // namespace

BakeUiView inspect_bake(const BakeUiRoom &room, const BakeUiState &state) {
  auto request = room.request;
  const bool selected = identified(room) && !room.job.active() && state.owner == room.owner &&
                        state.scope == room.scope && state.job == room.job.id() &&
                        state.original == request.mode;
  if (selected) request.mode = state.mode;
  // Preview the explicit replacement plan. Never inherit a previous approval.
  request.replace_confirmed = request.protected_bake;
  if (!room.stale.empty()) request.current = false;
  const auto plan = plan_bake(request);
  const bool bake = plan.route == BakeRoute::Source || plan.route == BakeRoute::Destination;
  BakeUiView view;
  view.route = plan.route;
  view.mode = request.mode;
  view.enabled = identified(room) && !room.job.active() && room.skip.empty() &&
                 (bake || plan.route == BakeRoute::Import);
  view.confirming = view.enabled && request.protected_bake && selected && state.route == view.route;

  auto &lines = view.lines;
  lines.push_back(room.name.empty() ? room.owner : room.name);
  lines.push_back("Source: " + (room.source.empty() ? std::string("Unknown") : room.source));
  lines.push_back(std::string("Route: ") + route_name(plan.route));
  lines.push_back(request.uv2 ? "UV2 ready" : "UV2 not ready");
  lines.push_back(request.width && request.height ?
      "Resolution: " + std::to_string(request.width) + " x " + std::to_string(request.height) :
      "Resolution unknown");
  if (!room.stale.empty()) lines.push_back("Stale: " + room.stale);
  else if (!request.current) lines.push_back("No verified current atlas");
  if (plan.route == BakeRoute::Import)
    lines.push_back(plan.suppress_direct ? "Suppress matching direct lights after import" : "Indirect only; keep direct lights live");
  else if (plan.route == BakeRoute::Source)
    lines.push_back(request.flags & 4u ? "Include direct lighting" : "Bake indirect lighting only");
  else if (plan.route == BakeRoute::Destination) lines.push_back("Destination controls direct lighting");
  else lines.push_back("Direct lighting unchanged");
  if (bake) lines.push_back(plan.estimate_ms ? "Estimate: " + std::to_string(plan.estimate_ms) + " ms" : "Estimate unavailable");
  if (request.protected_bake) lines.push_back("Authored lighting protected");
  if (!identified(room)) lines.push_back("Skipped: missing owner or session");
  else if (!room.skip.empty()) lines.push_back("Skipped: " + room.skip);
  else lines.push_back((!view.enabled && !room.job.active() ? "Skipped: " : "") + plan.reason);
  if (room.job.phase() != BakePhase::Idle) {
    std::string status = phase_name(room.job.phase());
    if (room.job.active()) status += " " + std::to_string(room.job.percent()) + "%";
    lines.push_back(status);
  }
  if (view.confirming) lines.push_back("Replace authored lighting for this object?");
  return view;
}

BakeUiAction bake_ui_click(const BakeUiRoom &room, BakeUiState &state, BakeUiClick click) {
  const auto view = inspect_bake(room, state);
  state = {};
  if (!identified(room)) return {};
  BakeUiAction out{BakeUiKind::None, room.owner, room.scope, room.job.id(), false, view.route, view.mode};
  if (!room.job.active() && (click == BakeUiClick::Automatic || click == BakeUiClick::Blendity ||
                             click == BakeUiClick::Destination || click == BakeUiClick::Lights)) {
    BakeMode mode = BakeMode::Automatic;
    if (click == BakeUiClick::Blendity) mode = BakeMode::Blendity;
    if (click == BakeUiClick::Destination) mode = BakeMode::Destination;
    if (click == BakeUiClick::Lights) mode = BakeMode::Lights;
    state = {room.owner, room.scope, BakeRoute::Keep, mode, room.job.id(), room.request.mode};
    return {};
  }
  if (click == BakeUiClick::Reveal) out.kind = BakeUiKind::Reveal;
  else if (click == BakeUiClick::Cancel && room.job.active()) out.kind = BakeUiKind::Cancel;
  else if (view.enabled && (click == BakeUiClick::Begin || click == BakeUiClick::Confirm)) {
    if (click == BakeUiClick::Begin && room.request.protected_bake) {
      state = {room.owner, room.scope, view.route, view.mode, room.job.id(), room.request.mode};
      return {};
    }
    if (click == BakeUiClick::Confirm && !view.confirming) return {};
    out.kind = view.route == BakeRoute::Import ? BakeUiKind::Import : BakeUiKind::Start;
    out.replace = view.confirming;
  }
  return out;
}

BakeUiAction draw_bake_ui(ui::Context &u, ui::Layout &lay, BakeUiState &state,
                          const std::vector<BakeUiRoom> &rooms) {
  auto line = [&](const std::string &s) {
    for (const auto &span : u.wrap_lines(s, lay.area.w - lay.indent))
      u.label(lay.row(), s.substr(span.first, span.second - span.first));
  };
  line(rooms.empty() ? "Bake lighting - select objects to inspect" : "Bake lighting");
  BakeUiAction action;
  bool clicked = false, pending = false;
  for (const auto &room : rooms) {
    const auto view = inspect_bake(room, state);
    pending |= view.confirming || (state.route == BakeRoute::Keep && state.owner == room.owner &&
        state.scope == room.scope && state.job == room.job.id() && !room.job.active() &&
        state.original == room.request.mode);
    lay.space(u.px(6));
    for (const auto &s : view.lines) line(s);
    if (!identified(room)) continue;
    u.push_id(room.scope.c_str());
    u.push_id(room.owner.c_str());
    u.push_id(u.id(room.job.id()));
    u.push_id(route_name(view.route));
    auto button = [&](const char *label, BakeUiClick click, bool selected = false) {
      if (u.button(lay.row(), label, selected) && !clicked) {
        clicked = true;
        action = bake_ui_click(room, state, click);
      }
    };
    button("Reveal", BakeUiClick::Reveal);
    if (!room.job.active() && !view.confirming && room.request.ready && room.skip.empty()) {
      button("Automatic", BakeUiClick::Automatic, view.mode == BakeMode::Automatic);
      button("Blendity", BakeUiClick::Blendity, view.mode == BakeMode::Blendity);
      button("Destination", BakeUiClick::Destination, view.mode == BakeMode::Destination);
      button("Lights only", BakeUiClick::Lights, view.mode == BakeMode::Lights);
    }
    if (room.job.active()) button("Cancel", BakeUiClick::Cancel);
    else if (view.confirming) {
      button("Replace", BakeUiClick::Confirm);
      button("Back", BakeUiClick::Back);
    } else if (view.enabled) {
      button(room.request.protected_bake ? "Review" : view.route == BakeRoute::Import ? "Import" : "Start",
             BakeUiClick::Begin);
    }
    u.pop_id();
    u.pop_id();
    u.pop_id();
    u.pop_id();
  }
  if (!clicked && !pending) state = {};
  return action;
}
}  // namespace bl::ll125
