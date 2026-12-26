// SPDX-License-Identifier: GPL-2.0-or-later
#include "ll125_monitor.h"
#include "../ui.h"

#include <algorithm>
#include <limits>
#include <map>
#include <sstream>

namespace bl::ll125::monitor {

Preview preview(const std::string &project, const std::vector<Asset> &assets)
{
  Preview result;
  if (project.empty()) return result;

  // Any conflicting record for the same identity invalidates its ownership proof.
  std::map<std::string, const Asset *> unique;
  for (const Asset &asset : assets) {
    if (asset.project != project || asset.id.empty()) continue;
    auto entry = unique.emplace(asset.id, &asset);
    if (!entry.second) entry.first->second = nullptr;
  }
  for (const auto &[id, asset] : unique) {
    if (!asset || !asset->owned) continue;
    if (asset->bytes > (std::numeric_limits<std::uint64_t>::max)() - result.generated_bytes) {
      result = {};
      result.overflow = true;
      return result;
    }
    result.generated_bytes += asset->bytes;
    if (!asset->unchanged || !asset->live_complete || !asset->offline_complete ||
        asset->live_referenced || asset->offline_referenced) {
      continue;
    }
    result.candidates.push_back(id);
    result.reclaimable_bytes += asset->bytes;
  }
  return result;
}

Monitor::Monitor(const Binding &binding) : binding_(binding) {}

bool Monitor::observe(const Binding &source, const Snapshot &next)
{
  if (!matches(binding_, source)) return false;
  if (observed_ && (next.elapsed_ms <= current_.elapsed_ms ||
                    next.sent_bytes < current_.sent_bytes || next.dropped < current_.dropped)) {
    return false;
  }
  if (!next.failed) retried_ = false;
  current_ = next;
  observed_ = true;
  return true;
}

bool Monitor::pause(const Binding &target)
{
  if (paused_ || !matches(binding_, target)) return false;
  paused_ = true;
  return true;
}

bool Monitor::resume(const Binding &target)
{
  if (!paused_ || !matches(binding_, target)) return false;
  paused_ = false;
  return true;
}

bool Monitor::can_pump(const Binding &target) const
{
  return !paused_ && matches(binding_, target);
}

bool Monitor::retry(const Binding &target, const std::function<bool()> &requeue)
{
  if (!can_retry() || !can_pump(target) || !requeue || !requeue()) return false;
  retried_ = true;
  return true;
}

std::vector<std::string> Monitor::rows() const
{
  using std::to_string;
  if (!matches(binding_, binding_)) return {"Transfer unavailable"};
  std::vector<std::string> lines{paused_ ? "Paused" : "Queue enabled"};
  if (retried_) lines.emplace_back("Retry queued");
  else if (current_.failed) lines.emplace_back(paused_ ? "Resume to retry" : "Transfer failed");
  if (observed_) {
    lines.push_back("Duration " + to_string(current_.elapsed_ms) + " ms");
    lines.push_back("Queue " + to_string(current_.depth));
    if (current_.elapsed_ms) {
      const double rate = double(current_.sent_bytes) * 1000.0 / double(current_.elapsed_ms);
      std::ostringstream value;
      value << rate;
      lines.push_back("Average " + value.str() + " B/s");
    }
    else lines.emplace_back("Average unavailable");
    lines.push_back("Dropped changes " + to_string(current_.dropped));
  }
  else lines.emplace_back("Awaiting transfer sample");
  lines.emplace_back("Generated storage unknown");
  return lines;
}

std::vector<std::string> Monitor::rows(const Preview &storage) const
{
  auto lines = rows();
  if (!matches(binding_, binding_) || storage.overflow) return lines;
  lines.back() = "Verified generated " + std::to_string(storage.generated_bytes) + " B";
  lines.push_back("Cleanup preview " + std::to_string(storage.candidates.size()) +
                  (storage.candidates.size() == 1 ? " asset, " : " assets, ") +
                  std::to_string(storage.reclaimable_bytes) + " B");
  return lines;
}

Action draw_monitor(ui::Context &u, ui::Layout &lay, const Monitor *selected, const Preview *storage, bool retry_supported)
{
  if (!selected || !matches(selected->binding(), selected->binding())) {
    u.label(lay.row(), "Transfer monitor unavailable", u.theme.text_dim);
    return Action::None;
  }
  for (const auto &line : storage ? selected->rows(*storage) : selected->rows()) {
    for (const auto &span : u.wrap_lines(line, std::max(1, lay.area.w - u.px(6))))
      u.label(lay.row(), line.substr(span.first, span.second - span.first));
  }
  auto button = [&](const char *key, const char *label) {
    const auto row = lay.row();
    if (u.record_buttons) u.button_rects[std::string("livelink:monitor:") + key] = row;
    return u.button(row, label);
  };
  Action action = Action::None;
  if (selected->paused()) {
    if (button("resume", "Resume")) action = Action::Resume;
  }
  else {
    if (button("pause", "Pause")) action = Action::Pause;
    if (retry_supported && selected->can_retry() && button("retry", "Retry")) action = Action::Retry;
  }
  return action;
}

}  // namespace bl::ll125::monitor
