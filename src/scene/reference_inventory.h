// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../core/revision_journal.h"
#include "reference_filters.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>

namespace bl::reference_inventory {

struct Source {
  std::string engine;
  link_identity::Scope scope;
  std::uint64_t session = 0;  // Local connection generation, renewed on reconnect.
};

enum class Coverage { Disconnected, Unloaded, Partial, Complete };
enum class Result { Keep, Hide, Present, Deleted };

// One received batch. Complete requires an authoritative whole-scene enumeration
// before filtering. Count all declared rows, including explicit deletion events.
class Inventory {
 public:
  Inventory(Source sender, Coverage coverage, std::size_t expected_rows);
  void observe(const link_identity::Target &target, reference_filters::Decision decision);
  void confirm_deleted(const link_identity::Target &target);

  // After ingestion, compare against the live source and R4 checkpoint. The adapter
  // supplies a comparable revision for this placement, or zero if unavailable.
  // Only Deleted is evidence for R7. No result mutates the scene or its journal.
  Result evaluate(const Source &active, const link_identity::Target &tracked,
                  const RecoveryRecord *checkpoint, std::uint64_t evidence_revision) const;

 private:
  void add(const link_identity::Target &target, Result result);

  Source sender_;
  Coverage coverage_;
  std::size_t expected_;
  bool valid_ = true;
  std::map<std::string, Result> rows_;
};

}  // namespace bl::reference_inventory
