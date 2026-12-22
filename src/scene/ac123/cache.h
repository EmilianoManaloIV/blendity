// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "api.h"

#include <list>
#include <mutex>

namespace bl::ac123 {

// Call after input validation. Encode every external fitter option in extra.
// Only cache deterministic, owner-independent local fits. Recheck before apply.
class FitCache {
 public:
  explicit FitCache(std::size_t capacity = 32) : capacity_(capacity) {}
  bool lookup(const FitInput &input, FitResult &out, uint32_t revision = 1,
              const std::string &extra = {});
  bool store(const FitInput &input, const FitResult &result, uint32_t revision = 1,
             const std::string &extra = {});
  // Each region snapshot must list every contributing face, including neighbours.
  // Pass an empty list for topology changes or unknown dirty coverage.
  void invalidate(uint64_t source, const std::vector<uint64_t> &dirty_faces);
  void clear();
  std::size_t size() const;

 private:
  struct Entry {
    std::string key;
    FitResult result;
    std::vector<uint64_t> faces;
  };
  const std::size_t capacity_;
  mutable std::mutex mutex_;
  std::list<Entry> entries_;
};
}  // namespace bl::ac123
