// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_assets_service.h"

#include <utility>

namespace bl::artist126::assets {
namespace {
// Probes and inventory reads may outlive their connection. The native writer
// also checks the ticket inside its transaction, including branch and scope.
Commit guarded(Endpoint &endpoint, uint64_t epoch) {
  if (!endpoint.commit) return {};
  return [&endpoint, epoch](const Asset &before, const Catalog &staged) {
    return endpoint.currentEpoch() == epoch &&
           matches_sync(staged, endpoint.receipt, epoch) && endpoint.commit(before, staged);
  };
}

std::string restore_command(Endpoint &endpoint, uint64_t epoch, const std::string &id) {
  switch (restore(endpoint.catalog, endpoint.receipt, epoch, id, endpoint.probe, guarded(endpoint, epoch))) {
    case RestoreResult::Restored: return "Restored " + id + " to its original path.";
    case RestoreResult::Stale: return "Sync changed. Refresh this destination.";
    case RestoreResult::NotRecovered: return "Asset is absent from Recovery.";
    case RestoreResult::Unverified: return "Cannot verify the recovered file and its ownership.";
    case RestoreResult::PathConflict: return "Original path occupied. Keep both files and resolve the conflict.";
    case RestoreResult::CommitDeclined: return "Destination declined restore. Check permissions and conflicts.";
  }
  return "Restore unavailable.";
}

std::string layout_command(Endpoint &endpoint, bool apply, uint64_t epoch) {
  auto prior = std::exchange(endpoint.preview, std::nullopt);
  if (apply && (!prior || endpoint.previewEpoch != epoch))
    return "Preview this destination again before moving files.";
  std::vector<LayoutEntry> occupied;
  if (!endpoint.inventory || !endpoint.inventory(occupied) || endpoint.currentEpoch() != epoch)
    return "Cannot verify the destination inventory. No files moved.";
  if (!apply) {
    LayoutPreview plan;
    if (!preview_layout(endpoint.catalog, occupied, plan))
      return "The inventory has conflicting or unsupported paths. No files moved.";
    std::string result = std::to_string(plan.moves().size()) + (plan.moves().size() == 1 ? " proposed move" : " proposed moves");
    for (const auto &move : plan.moves())
      result += "\n" + move.before.path + " -> " + move.path;
    endpoint.preview = std::move(plan);
    endpoint.previewEpoch = epoch;
    return result;
  }
  auto result = apply_layout(endpoint.catalog, occupied, *prior, guarded(endpoint, epoch),
                             [&] { return endpoint.currentEpoch() != epoch; });
  return std::to_string(result.moved) + (result.moved == 1 ? " file moved. " : " files moved. ") +
         (result.status == LayoutStatus::Complete ? "Layout complete." :
          "Migration stopped. Check file ownership, permissions and paths, then preview again.");
}
}  // namespace

Maintenance finish_sync(Endpoint &endpoint, uint64_t utcNow, std::string_view retentionDays) {
  endpoint.preview.reset();
  if (!endpoint.currentEpoch || !utcNow || utcNow < endpoint.lastUtc) return {};
  const auto epoch = endpoint.currentEpoch();
  if (!matches_sync(endpoint.catalog, endpoint.receipt, epoch)) return {};
  // Reopened sessions have no in-memory high-water mark. Persisted recovery
  // dates still establish a lower bound for the current clock.
  for (const auto &entry : endpoint.catalog.entries())
    if (entry.second.recoveredAt > utcNow) return {};
  endpoint.lastUtc = utcNow;
  Maintenance result;
  result.recovery = cleanup(endpoint.catalog, endpoint.receipt, epoch, utcNow,
                            endpoint.probe, guarded(endpoint, epoch));
  if (endpoint.currentEpoch() == epoch)
    result.expiry = expire(endpoint.catalog, endpoint.receipt, epoch, utcNow,
                           retentionDays, endpoint.probe, guarded(endpoint, epoch));
  return result;
}

std::string asset_command(const std::vector<std::string> &tokens,
                          const std::weak_ptr<Endpoint> &selected,
                          std::string_view retentionDays) {
  if (tokens.size() < 2 || tokens[0] != "livelink" || tokens[1] != "assets")
    return "Expected livelink assets.";
  const auto endpoint = selected.lock();
  const std::string policy = "Recovery retention in days = " + std::string(retentionDays.empty() ? "7" : retentionDays) + ". ";
  if (!endpoint || !endpoint->currentEpoch)
    return policy + "Select a connected destination with managed asset support.";
  const uint64_t epoch = endpoint->currentEpoch();
  if (!matches_sync(endpoint->catalog, endpoint->receipt, epoch)) {
    endpoint->preview.reset();
    return policy + "Waiting for a complete matching sync.";
  }
  if (tokens.size() == 2) {
    std::string status = policy + endpoint->catalog.destination();
    for (const auto &[id, asset] : endpoint->catalog.entries()) {
      status += "\n" + id + " " + (asset.recoveredAt ? "Recovery/" + asset.originalPath : asset.path);
      status += " (" + std::to_string(asset.users.size()) + (asset.users.size() == 1 ? " reference)" : " references)");
    }
    return status;
  }
  if (tokens.size() == 3 && (tokens[2] == "preview" || tokens[2] == "apply"))
    return layout_command(*endpoint, tokens[2] == "apply", epoch);
  if (tokens.size() == 4 && tokens[2] == "restore") {
    endpoint->preview.reset();
    return restore_command(*endpoint, epoch, tokens[3]);
  }
  return "Use livelink assets [preview|apply|restore <asset ID>].";
}

namespace {
std::shared_ptr<Endpoint> resolve(const std::weak_ptr<const Dispatch> &selected) {
  const auto dispatch = selected.lock();
  if (!dispatch || !dispatch->epoch) return {};
  auto endpoint = dispatch->endpoint.lock();
  if (!endpoint || !endpoint->currentEpoch || endpoint->currentEpoch() != dispatch->epoch ||
      !matches_sync(endpoint->catalog, endpoint->receipt, dispatch->epoch)) return {};
  return endpoint;
}
}  // namespace

bool queue_command(const std::weak_ptr<const Dispatch> &selected, std::vector<std::string> tokens,
                   std::string days, Output output) {
  const auto dispatch = selected.lock();
  if (!dispatch || !dispatch->enqueue || !output) return false;
  return dispatch->enqueue([selected, tokens = std::move(tokens), days = std::move(days),
                            output = std::move(output)] {
    auto endpoint = resolve(selected);
    if (!endpoint) return output("Destination changed. Wait for a complete sync.");
    const std::string text = asset_command(tokens, endpoint, days);
    std::size_t first = 0;
    while (first < text.size()) {
      const auto end = text.find('\n', first);
      output(text.substr(first, end - first));
      if (end == std::string::npos) break;
      first = end + 1;
    }
  });
}

bool queue_maintenance(const std::weak_ptr<const Dispatch> &selected, uint64_t utcNow,
                       std::string days, std::function<void(const Maintenance &)> complete) {
  const auto dispatch = selected.lock();
  if (!dispatch || !dispatch->enqueue || !complete) return false;
  return dispatch->enqueue([selected, utcNow, days = std::move(days), complete = std::move(complete)] {
    auto endpoint = resolve(selected);
    complete(endpoint ? finish_sync(*endpoint, utcNow, days) : Maintenance{});
  });
}

}  // namespace bl::artist126::assets
