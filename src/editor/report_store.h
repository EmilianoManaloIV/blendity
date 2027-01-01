// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace bl::reports {
struct Record {
  std::string id, text;
  int64_t timestamp = 0;
  bool pinned = false, fresh = false;
};

struct History {
  int days = 30, mib = 32;
  bool over_budget = false, failed = false;
  std::vector<Record> records;
  void load();
  void save_limits();
  bool pin(Record &record);
  bool dismiss(Record &record);
  bool erase(const Record &record);
};

std::string redact(const std::string &text);
}  // namespace bl::reports
