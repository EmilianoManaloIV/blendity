// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "a126_lighting_binding.h"

#include <functional>

namespace bl::artist126::lighting {

enum class BakeAssetKind { Lightmap, LightProbe, ReflectionProbe, LightVolume };

struct BakeReference {
  BakeAssetKind kind = BakeAssetKind::Lightmap;
  std::string asset;  // Native persistent asset token; resolved by the receiver.
  std::optional<LightmapBinding> binding;  // Required for atlas pages only.
};

struct RecoveryRecord {
  uint32_t version = 1;
  LightingTarget target;
  BakeAssetKind kind = BakeAssetKind::Lightmap;
  uint64_t latest_revision = 0, applied_revision = 0;
  bool deleted = false;
  std::optional<BakeReference> current, previous;
};

struct ReplacementTicket {
  LightingTarget target;
  std::string session;
  uint64_t revision = 0, attempt = 0;
};

// Checks the actual native asset, including compatibility with the current
// geometry/atlas manifest, before the receiver adopts the reference.
using CheckBakeReference = std::function<bool(const BakeReference &)>;

// One instance per persistent target on the receiver's editor thread. Store the
// record with the scene link. Open a new session on reconnect or reopen.
class LightingRecovery {
 public:
  LightingRecovery(LightingTarget target, std::string session, BakeAssetKind kind = BakeAssetKind::Lightmap);

  const RecoveryRecord &record() const { return record_; }
  std::optional<ReplacementTicket> begin(uint64_t revision, bool local_override);
  bool replace(const ReplacementTicket &ticket, const BakeReference &replacement,
               const CheckBakeReference &check, bool local_override);
  bool cancel(const ReplacementTicket &ticket);
  bool rollback(const CheckBakeReference &check, bool local_override);
  bool remove(uint64_t revision, bool local_override);
  bool restore(uint64_t revision, bool local_override);
  bool reopen(const RecoveryRecord &saved, const CheckBakeReference &check, bool local_override);

 private:
  bool pending(const ReplacementTicket &ticket) const;

  RecoveryRecord record_;
  std::string session_;
  uint64_t serial_ = 0;
  bool loaded_ = false;
  std::optional<ReplacementTicket> pending_;
};

}  // namespace bl::artist126::lighting
