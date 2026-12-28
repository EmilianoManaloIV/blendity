// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_probes_1200.h"

#include <string_view>
#include <utility>

namespace bl::artist126::probes {
namespace {

constexpr uint64_t kCompareRevision = 1;
// Leave room for the Live Link envelope under the Godot receiver's 4 MiB line limit.
constexpr size_t kMaxCaptureBody = (4u << 20) - (4u << 10);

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
  return ReflectionCapture(start.scene_key, ll125::probe_body(placement), std::move(body));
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
