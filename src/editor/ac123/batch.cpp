// SPDX-License-Identifier: GPL-2.0-or-later
#include "batch.h"

#include <limits>
#include <utility>

namespace bl::ac123 {
bool BatchPreview::add(Snapshot input, FitResult result) {
  if (!input || !input->token.owner || applied_ || cancel_.cancelled()) return false;
  const RequestToken token = input->token;
  if (entries_.count(token.owner) ||
      (!entries_.empty() && entries_.begin()->second.input->token.scene != token.scene)) return false;
  Status status = result.token == token ? result.status : Status::Stale;
  if (status == Status::Ready) status = check_apply(*input, result, token, cancel_);
  if (cancel_.cancelled()) return false;
  entries_.emplace(token.owner, BatchRow{std::move(input), std::move(result), status});
  return true;
}

bool BatchPreview::choose(uint64_t owner, bool selected) {
  auto it = entries_.find(owner);
  if (applied_ || cancel_.cancelled() || it == entries_.end() || it->second.status != Status::Ready)
    return false;
  it->second.chosen = selected;
  return true;
}

BatchPreview::Rows BatchPreview::rows(bool failed_only) const {
  Rows found;
  if (cancel_.cancelled() || applied_) return found;
  for (const auto &entry : entries_) {
    const BatchRow &row = entry.second;
    if (!failed_only || row.status != Status::Ready) found.push_back(&row);
  }
  return found;
}

namespace {
struct BatchTotal {
  size_t count = 0;
  uint64_t cost = 0;
  bool overflow = false;

  void add(uint64_t value) {
    ++count;
    if (value > (std::numeric_limits<uint64_t>::max)() - cost) overflow = true;
    else cost += value;
  }

  std::string label() const { return overflow ? "overflow" : std::to_string(cost); }
};
}  // namespace

std::string BatchPreview::summary() const {
  if (applied_) return "Batch applied";
  if (cancel_.cancelled()) return "Batch cancelled";
  BatchTotal ready, chosen;
  for (const auto &entry : entries_) {
    const BatchRow &row = entry.second;
    if (row.status != Status::Ready) continue;
    ready.add(row.result.cost);
    if (row.chosen) chosen.add(row.result.cost);
  }
  return std::to_string(ready.count) + " ready (cost " + ready.label() + "), " +
         std::to_string(entries_.size() - ready.count) + " failed, " +
         std::to_string(chosen.count) + " selected (cost " + chosen.label() + ")";
}

Status BatchPreview::apply(const Current &current, const Commit &commit) {
  if (applied_) return Status::Stale;
  if (cancel_.cancelled()) return Status::Cancelled;
  if (!current || !commit) return Status::Invalid;
  Rows chosen;
  for (auto &entry : entries_) {
    BatchRow &row = entry.second;
    if (!row.chosen) continue;
    const Status status = check_apply(*row.input, row.result, current(entry.first), cancel_);
    if (cancel_.cancelled()) return Status::Cancelled;
    if (status != Status::Ready) {
      row.status = status;
      // A retry must never silently publish a smaller selection.
      for (auto &item : entries_) item.second.chosen = false;
      return status;
    }
    chosen.push_back(&row);
  }
  if (chosen.empty()) return Status::Invalid;
  if (cancel_.cancelled()) return Status::Cancelled;
  if (!commit(chosen)) return Status::Invalid;
  applied_ = true;
  return Status::Ready;
}
}  // namespace bl::ac123
