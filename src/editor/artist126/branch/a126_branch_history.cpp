// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_branch_history.h"

#include <algorithm>

namespace bl::artist126::branch {
namespace {

// The renderer marks edges outside the visible drawing. Keep per-row storage
// bounded even when an unusually wide history has thousands of live lanes.
constexpr size_t retained_lanes = 16;

}  // namespace

size_t HistoryGraph::lane_for(const std::string &oid) {
  const auto existing = std::find(lanes_.begin(), lanes_.end(), oid);
  if (existing != lanes_.end()) return static_cast<size_t>(existing - lanes_.begin());
  const auto open = std::find(lanes_.begin(), lanes_.end(), std::string{});
  if (open == lanes_.end()) {
    lanes_.push_back(oid);
    return lanes_.size() - 1;
  }
  *open = oid;
  return static_cast<size_t>(open - lanes_.begin());
}

void HistoryGraph::append(const std::vector<Commit> &commits) {
  for (const auto &commit : commits) {
    HistoryRow row;
    for (size_t i = 0; i < lanes_.size(); ++i) {
      if (lanes_[i].empty()) continue;
      if (i < retained_lanes) row.incoming.push_back(i);
      else row.additional_lanes = true;
    }
    row.lane = lane_for(commit.oid);
    lanes_[row.lane].clear();
    for (const auto &parent : commit.parents) {
      const auto lane = lane_for(parent);
      if (lane < retained_lanes) row.parents.push_back(lane);
      else row.additional_lanes = true;
    }
    while (!lanes_.empty() && lanes_.back().empty()) lanes_.pop_back();
    rows_.push_back(std::move(row));
  }
}

std::string history_display(std::string_view value) {
  std::string safe(value);
  for (char &c : safe) {
    if (static_cast<unsigned char>(c) < 32 || c == 127) c = ' ';
  }
  return safe;
}

std::string history_refs(const Commit &commit) {
  std::string labels;
  for (const auto &ref : commit.refs) labels += (labels.empty() ? "" : ", ") + history_display(ref);
  return labels;
}

}  // namespace bl::artist126::branch
