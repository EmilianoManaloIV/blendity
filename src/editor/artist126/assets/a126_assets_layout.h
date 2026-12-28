// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "a126_assets_catalog.h"

#include <cstddef>
#include <functional>
#include <vector>

namespace bl::artist126::assets {

// The caller lists occupied content paths, including unmanaged files and directories.
// Reserve a primary filename when native metadata would prevent use of that name.
// A directory may be omitted if one of its descendants is present in the inventory.
struct LayoutEntry {
  std::string path;
  bool directory = false;
};

struct LayoutMove {
  Asset before;
  std::string path;
};

enum class LayoutStatus { Complete, Stale, Cancelled, Declined };

struct LayoutResult {
  LayoutStatus status = LayoutStatus::Stale;
  std::size_t moved = 0;
};

class LayoutPreview;

// Perform one guarded atomic native change and persist the staged catalog within it.
// The staged entry's absence means expiry. Otherwise recoveredAt selects the root.
// Revalidate the scope, authorizations, native identity, ownership and fingerprint
// and refuse conflicts, including metadata and native references. Preserve links and
// metadata on moves. Return false with the native state intact. Do not re-enter.
using Commit = std::function<bool(const Asset &before, const Catalog &staged)>;
using CancelLayout = std::function<bool()>;

bool preview_layout(const Catalog &catalog, const std::vector<LayoutEntry> &occupied,
                    LayoutPreview &preview);
LayoutResult apply_layout(Catalog &catalog, const std::vector<LayoutEntry> &occupied,
                          const LayoutPreview &preview, const Commit &commit,
                          const CancelLayout &cancel = {});

class LayoutPreview {
 public:
  const std::vector<LayoutMove> &moves() const { return moves_; }

 private:
  friend bool preview_layout(const Catalog &, const std::vector<LayoutEntry> &, LayoutPreview &);
  friend LayoutResult apply_layout(Catalog &, const std::vector<LayoutEntry> &,
                                   const LayoutPreview &, const Commit &, const CancelLayout &);

  bool valid_ = false;
  std::string project_, destination_, branch_;
  std::vector<LayoutMove> moves_;
};

// Use a fresh native inventory at apply. The caller serializes catalog access and
// callbacks must not throw or modify it. Cancellation is checked between moves.
// Completed moves survive a cancellation or decline. Get a fresh preview to resume.

}  // namespace bl::artist126::assets
