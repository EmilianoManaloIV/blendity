// SPDX-License-Identifier: GPL-2.0-or-later
#include "reference_inventory.h"

#include <utility>

namespace bl::reference_inventory {
namespace {

// The adapter has already established native ownership. Only the placement
// matters here, so a mesh replacement or transform change preserves membership.
std::string placement_key(const Source &source, const link_identity::Target &target)
{
  const auto id = reference_identity::identify(source.engine, source.scope, target,
                                               reference_identity::Origin::Native, Mat4::identity());
  return id ? id->placement : std::string{};
}

}  // namespace

Inventory::Inventory(Source sender, Coverage coverage, std::size_t expected_rows)
    : sender_(std::move(sender)), coverage_(coverage), expected_(expected_rows)
{
}

void Inventory::add(const link_identity::Target &target, Result result)
{
  if (!valid_) return;
  const auto key = placement_key(sender_, target);
  // A duplicate could mask a missing row, even when the declared count matches.
  if (key.empty() || rows_.size() >= expected_ || !rows_.emplace(key, result).second)
    valid_ = false;
}

void Inventory::observe(const link_identity::Target &target, reference_filters::Decision decision)
{
  using reference_filters::Decision;
  if (decision == Decision::Include) add(target, Result::Present);
  else if (decision == Decision::Filtered) add(target, Result::Hide);
  else valid_ = false;
}

void Inventory::confirm_deleted(const link_identity::Target &target)
{
  add(target, Result::Deleted);
}

Result Inventory::evaluate(const Source &active, const link_identity::Target &tracked,
                           const RecoveryRecord *checkpoint, std::uint64_t evidence_revision) const
{
  if (!valid_ || rows_.size() != expected_) return Result::Keep;
  if (coverage_ != Coverage::Complete && coverage_ != Coverage::Partial) return Result::Keep;
  if (!active.session || active.session != sender_.session || active.engine != sender_.engine ||
      !(active.scope == sender_.scope)) return Result::Keep;
  if (!checkpoint) return Result::Keep;
  const auto &last = checkpoint->confirmed;
  if (!last.revision || last.content_id.empty() || evidence_revision <= last.revision) return Result::Keep;
  const auto key = placement_key(active, tracked);
  if (key.empty() || key != last.stream) return Result::Keep;
  const auto row = rows_.find(key);
  if (row != rows_.end()) return row->second;
  return coverage_ == Coverage::Complete ? Result::Deleted : Result::Keep;
}

}  // namespace bl::reference_inventory
