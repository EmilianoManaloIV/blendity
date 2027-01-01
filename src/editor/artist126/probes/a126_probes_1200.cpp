// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_probes_1200.h"

#include "../../../core/core.h"
#include "../../../core/hash.h"
#include "../../../render/reflection_probe.h"
#include "../../../scene/scene.h"

#include <atomic>
#include <chrono>
#include <filesystem>
#include <cstring>
#include <string_view>
#include <utility>

namespace bl::artist126::probes {
namespace {

constexpr uint64_t kCompareRevision = 1;
// Leave room for the Live Link envelope under the Godot receiver's 4 MiB line limit.
constexpr size_t kMaxCaptureBody = (4u << 20) - (4u << 10);

constexpr size_t kMaxProofs = 256;
constexpr size_t kMaxProofBytes = 16 + kMaxProofs * 16;
constexpr size_t kMaxRestoredBytes = 32u << 20;
constexpr char kProofMagic[] = "BLRPF001";

// The serialized placement includes the frame, bounds, mode, mask and capture
// settings. Hash the original samples too, before decimal wire conversion.
uint64_t capture_proof(const ReflectionCaptureStart &start, const ReflectionProbeBake &bake,
                       const std::string &placement) {
  if (!start.persistent_key) return 0;
  uint64_t h = hash_mix(start.persistent_key, start.placement.owner);
  h = mix_bytes(h, placement.data(), placement.size());
  h = hash_mix(h, bake.size);
  for (const auto &face : bake.faces)
    h = mix_bytes(h, face.data(), face.size() * sizeof(Vec3));
  return h;
}

bool publish_proofs(const std::string &path, const std::string &bytes) {
  static std::atomic<unsigned> serial{0};
  const auto suffix = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) +
                      "-" + std::to_string(serial++);
  const std::string temp = path + ".pending-" + suffix;
  if (!fs::write_file(temp, bytes)) {
    fs::remove_file(temp);
    return false;
  }
  std::error_code error;
  std::filesystem::rename(std::filesystem::u8path(temp), std::filesystem::u8path(path), error);
  if (error) fs::remove_file(temp);
  return !error;
}

}  // namespace

ReflectionCapture::ReflectionCapture(uint64_t scene_key, std::string placement_body, std::string capture_body)
    : scene_key_(scene_key), placement_body_(std::move(placement_body)), capture_body_(std::move(capture_body)) {}

std::optional<ReflectionCaptureStart> begin_reflection_capture(const GameObject &owner, uint64_t scene_key) {
  if (!scene_key) return std::nullopt;
  auto placement = ll125::probe_placement(owner, ll125::ProbeKind::Reflection, kCompareRevision);
  if (!placement || placement->mode == 2) return std::nullopt;
  return ReflectionCaptureStart{*placement, scene_key};
}

std::optional<ReflectionCapture> finish_reflection_capture(
    const ReflectionCaptureStart &start, const ReflectionProbeBake &bake) {
  // The native worker renders all layers. A restricted mask requires destination recapture.
  if (!start.scene_key || start.placement.mode == 2 || start.placement.mask != -1) return std::nullopt;
  // Lightmapped rays have no far cutoff. Only certify cubes whose six planes enclose the frozen scene.
  if (start.geometry.valid()) {
    const Vec3 eye = start.placement.spec.frame.position;
    const float far_plane = start.placement.far_clip;
    for (Vec3 delta : {start.geometry.min - eye, start.geometry.max - eye}) {
      if (!(std::abs(delta.x) < far_plane && std::abs(delta.y) < far_plane && std::abs(delta.z) < far_plane))
        return std::nullopt;
    }
  }
  auto placement = start.placement;
  placement.spec.revision = kCompareRevision;
  auto capture = ll125::ProbeCapture::reflection(placement, bake);
  if (!capture) return std::nullopt;
  auto body = ll125::probe_body(placement, &*capture);
  if (body.size() > kMaxCaptureBody) return std::nullopt;
  ReflectionCapture result(start.scene_key, ll125::probe_body(placement), std::move(body));
  result.proof_ = capture_proof(start, bake, result.placement_body_);
  return result;
}

bool save_reflection_proofs(const std::string &path, const std::map<uint64_t, ReflectionCapture> &captures) {
  std::string records;
  for (const auto &[id, capture] : captures) {
    const uint64_t proof = capture.proof();
    if (!proof || !id) continue;
    if (records.size() == kMaxProofs * 16) break;
    records.append(reinterpret_cast<const char *>(&id), 8);
    records.append(reinterpret_cast<const char *>(&proof), 8);
  }
  if (records.empty()) return !fs::exists(path) || fs::remove_file(path);
  const uint64_t checksum = fnv1a(records.data(), records.size());
  std::string bytes(kProofMagic, 8);
  bytes.append(reinterpret_cast<const char *>(&checksum), 8);
  return publish_proofs(path, bytes + records);
}

std::map<uint64_t, ReflectionCapture> restore_reflection_proofs(
    const std::string &path, Scene &scene, const std::map<uint64_t, ReflectionProbeBake> &bakes,
    uint64_t live_key, uint64_t persistent_key) {
  std::string bytes;
  if (!live_key || !persistent_key || !fs::read_prefix(path, kMaxProofBytes + 1, bytes) ||
      bytes.size() <= 16 || bytes.size() > kMaxProofBytes || bytes.size() % 16 ||
      bytes.compare(0, 8, kProofMagic)) return {};
  uint64_t checksum;
  std::memcpy(&checksum, bytes.data() + 8, 8);
  if (checksum != fnv1a(bytes.data() + 16, bytes.size() - 16)) return {};
  std::map<uint64_t, uint64_t> proofs;
  for (size_t offset = 16; offset < bytes.size(); offset += 16) {
    uint64_t id, proof;
    std::memcpy(&id, bytes.data() + offset, 8);
    std::memcpy(&proof, bytes.data() + offset + 8, 8);
    if (!id || !proof || !proofs.emplace(id, proof).second) return {};
  }
  std::map<uint64_t, ReflectionCapture> result;
  size_t remaining = kMaxRestoredBytes;
  for (const auto &[id, proof] : proofs) {
    const auto found = bakes.find(id);
    auto *owner = scene.find(id);
    if (!owner || found == bakes.end()) continue;
    auto start = begin_reflection_capture(*owner, live_key);
    if (!start) continue;
    start->persistent_key = persistent_key;
    const auto &bake = found->second;
    if (bake.size < 1 || bake.size > 128 || bake.from_unity || !bake.has_capture ||
        capture_proof(*start, bake, ll125::probe_body(start->placement)) != proof) continue;
    auto capture = finish_reflection_capture(*start, bake);
    if (!capture || capture->proof() != proof) continue;
    const auto size = capture->wire_size();
    if (size > remaining) break;
    remaining -= size;
    result.emplace(id, std::move(*capture));
  }
  return result;
}

ReflectionProbeTransfer reflection_probe_transfer(const ll125::ProbePlacement &placement,
                                                  uint64_t scene_key, uint64_t wire_revision,
                                                  const ReflectionCapture *capture) {
  if (!wire_revision || placement.spec.kind != ll125::ProbeKind::Reflection) return {};
  auto normalized = placement;
  normalized.spec.revision = kCompareRevision;
  auto body = ll125::probe_body(normalized);
  if (body.empty()) return {};
  const bool local_recapture = !capture || !capture->matches(scene_key, body);
  if (!local_recapture) body = capture->capture_body_;
  if (wire_revision != kCompareRevision) {
    // The v1 writer emits one revision on the placement and one on a present capture.
    // The capture payload consists of numbers and cannot contain either field.
    constexpr std::string_view revision_field = R"("revision":")";
    const auto placement_field = body.find(revision_field);
    if (placement_field == std::string::npos) return {};
    const auto placement_revision = placement_field + revision_field.size();
    const std::string revision = std::to_string(wire_revision);
    if (!local_recapture) {
      const auto capture_field = body.find(revision_field, placement_revision);
      if (capture_field == std::string::npos) return {};
      body.replace(capture_field + revision_field.size(), 1, revision);
    }
    body.replace(placement_revision, 1, revision);
  }
  return {std::move(body), local_recapture};
}

}  // namespace bl::artist126::probes
