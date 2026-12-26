// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_lighting_recovery.h"

#include <utility>

namespace bl::artist126::lighting {
namespace {

bool belongs_to(const BakeReference &reference, const LightingTarget &target, BakeAssetKind kind) {
  if (reference.kind != kind || !valid_lighting_token(reference.asset)) return false;
  if (reference.kind == BakeAssetKind::Lightmap)
    return reference.binding && reference.binding->target == target &&
           make_binding(*reference.binding, {UINT32_MAX, UINT32_MAX}).has_value();
  return !reference.binding &&
         (reference.kind == BakeAssetKind::LightProbe || reference.kind == BakeAssetKind::ReflectionProbe ||
          reference.kind == BakeAssetKind::LightVolume);
}

}  // namespace

LightingRecovery::LightingRecovery(LightingTarget target, std::string session, BakeAssetKind kind)
    : session_(std::move(session)) {
  record_.kind = kind;
  record_.target = std::move(target);
}

std::optional<ReplacementTicket> LightingRecovery::begin(uint64_t revision, bool local_override) {
  if (local_override || !valid_target(record_.target) || !valid_lighting_token(session_) || record_.deleted ||
      revision <= record_.applied_revision || revision < record_.latest_revision ||
      (pending_ && revision <= pending_->revision) || serial_ == UINT64_MAX)
    return std::nullopt;

  record_.latest_revision = revision;
  pending_ = ReplacementTicket{record_.target, session_, revision, ++serial_};
  return pending_;
}

bool LightingRecovery::pending(const ReplacementTicket &ticket) const {
  return pending_ && ticket.target == record_.target && ticket.session == session_ &&
         ticket.revision == pending_->revision && ticket.attempt == pending_->attempt;
}

bool LightingRecovery::replace(const ReplacementTicket &ticket, const BakeReference &replacement,
                               const CheckBakeReference &check, bool local_override) {
  if (!pending(ticket)) return false;
  auto candidate = replacement;
  const bool valid = !local_override && check && belongs_to(candidate, record_.target, record_.kind) &&
                     check(candidate);
  if (!pending(ticket)) return false;
  pending_.reset();
  if (!valid) return false;
  record_.previous = std::move(record_.current);
  record_.current = std::move(candidate);
  record_.applied_revision = ticket.revision;
  return true;
}

bool LightingRecovery::cancel(const ReplacementTicket &ticket) {
  if (!pending(ticket)) return false;
  pending_.reset();
  return true;
}

bool LightingRecovery::rollback(const CheckBakeReference &check, bool local_override) {
  if (local_override || !record_.previous || !check) return false;
  const auto revision = record_.latest_revision;
  const auto applied = record_.applied_revision;
  const auto serial = serial_;
  auto previous = *record_.previous;
  if (!check(previous) || revision != record_.latest_revision || applied != record_.applied_revision ||
      serial != serial_ || !record_.previous) return false;
  record_.current = std::move(previous);
  record_.previous.reset();
  record_.applied_revision = record_.latest_revision;
  pending_.reset();
  return true;
}

bool LightingRecovery::remove(uint64_t revision, bool local_override) {
  if (local_override || !valid_target(record_.target) || revision <= record_.latest_revision)
    return false;
  record_.deleted = true;
  record_.latest_revision = record_.applied_revision = revision;
  record_.current.reset();
  record_.previous.reset();
  pending_.reset();
  return true;
}

bool LightingRecovery::restore(uint64_t revision, bool local_override) {
  if (local_override || !record_.deleted || revision <= record_.latest_revision) return false;
  record_.deleted = false;
  record_.latest_revision = record_.applied_revision = revision;
  return true;
}

bool LightingRecovery::reopen(const RecoveryRecord &saved, const CheckBakeReference &check, bool local_override) {
  if (local_override || loaded_ || record_.latest_revision || !check || saved.version != 1 || !valid_target(saved.target) ||
      !(saved.target == record_.target) || saved.kind != record_.kind || saved.applied_revision > saved.latest_revision ||
      (saved.current && (!saved.applied_revision || !belongs_to(*saved.current, saved.target, saved.kind))) ||
      (saved.previous && (!saved.current || !belongs_to(*saved.previous, saved.target, saved.kind))) ||
      (saved.deleted && (saved.current || !saved.applied_revision || saved.applied_revision != saved.latest_revision)))
    return false;

  RecoveryRecord loaded = saved;
  if (loaded.previous && !check(*loaded.previous)) loaded.previous.reset();
  if (loaded.current && !check(*loaded.current)) {
    loaded.current = std::move(loaded.previous);
    loaded.previous.reset();
  }
  if (loaded_ || record_.latest_revision) return false;
  loaded_ = true;
  record_ = std::move(loaded);
  pending_.reset();
  return true;
}

}  // namespace bl::artist126::lighting
