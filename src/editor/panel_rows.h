// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../core/core.h"

#include <algorithm>

namespace bl::ui {

/* Per Context, reset once per frame so split views contribute to the same sample. */
struct PanelVisits {
  size_t hierarchy_names = 0, hierarchy_built = 0, hierarchy_drawn = 0;
  size_t project_scanned = 0, project_drawn = 0;
  size_t inspector_checked = 0, inspector_filtered = 0;
};

struct ProjectRows {
  std::vector<size_t> indices;
  std::vector<std::string> paths;
  std::string folder, search;
  bool valid = false;

  /* The listing is replaced as a whole. Keep indices, never pointers into a previous listing. */
  void update(const std::vector<DirEntry> &entries, const std::string &dir, const std::string &query, PanelVisits &visits) {
    if (valid && folder == dir && search == query) return;
    folder = dir;
    search = query;
    indices.clear();
    paths.clear();
    const std::string filter = to_lower(query);
    visits.project_scanned += entries.size();
    for (size_t i = 0; i < entries.size(); ++i) {
      if (!filter.empty() && to_lower(entries[i].name).find(filter) == std::string::npos) continue;
      indices.push_back(i);
      paths.push_back(fs::join(dir, entries[i].name));
    }
    valid = true;
  }

  /* Preserve rows touching either clip edge. Offset is relative to the first file, after the parent row. */
  struct Range { int first, end; };
  Range visible(int offset, int height, int rh) const {
    const int bottom = offset + height;
    return {std::max(0, offset - 1) / rh, std::min((int)indices.size(), bottom < 0 ? 0 : bottom / rh + 1)};
  }
};

/* Replay only the string predicate. Reflection still reads current values and lays out every matching control. */
class InspectorFilter {
  struct Row { std::string name; bool match; };
  std::vector<Row> rows_;
  std::string query_;
  size_t cursor_ = 0;

public:
  void begin(const std::string &query) {
    cursor_ = 0;
    if (query_ == query) return;
    query_ = query;
    rows_.clear();
  }

  bool matches(const char *name, PanelVisits &visits) {
    ++visits.inspector_checked;
    if (query_.empty()) return true;
    const size_t i = cursor_++;
    if (i < rows_.size() && rows_[i].name == name) return rows_[i].match;
    ++visits.inspector_filtered;
    const bool match = to_lower(name).find(query_) != std::string::npos;
    if (i < rows_.size()) rows_[i] = {name, match};
    else if (i < 1024) rows_.push_back({name, match});  // bound retention for repeated component arrays
    return match;
  }
};

}  // namespace bl::ui
