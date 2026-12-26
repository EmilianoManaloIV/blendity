// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"

#include "../../../src/editor/artist126/physics/a126_physics_timing.h"

namespace {
using namespace bl::artist126::physics;

CollisionUpdate timing_sample(uint64_t revision, CollisionTiming timing, CollisionShape shape,
                              CollisionSource source) {
  CollisionUpdate update;
  update.revision = revision;
  update.timing = timing;
  update.shape = shape;
  update.source = source;
  return update;
}

void check_no_collision_action(const CollisionActions &actions) {
  CHECK(!actions.clear);
  CHECK(!actions.move);
  CHECK(!actions.cancel_fit);
  CHECK(!actions.fit);
}

}  // namespace

void test_a126_physics_controller();
void test_a126_physics_timing() {
  test_a126_physics_controller();
  test("Collision follows drags immediately and only fits from accurate geometry", [] {
    for (const auto timing : {CollisionTiming::Adaptive, CollisionTiming::Continuous,
                              CollisionTiming::Manual}) {
      for (const auto shape : {CollisionShape::Primitive, CollisionShape::Complex}) {
        CollisionTimingState state;
        auto sample = timing_sample(10, timing, shape, CollisionSource::Simplified);
        sample.pose_changed = sample.geometry_changed = true;
        const auto proxy = state.update(sample);
        CHECK(proxy.move);
        CHECK(!proxy.clear);
        CHECK(!proxy.fit);
        CHECK(state.stale() == (timing == CollisionTiming::Manual));
        check_no_collision_action(state.update(sample));

        sample.source = CollisionSource::AccurateDrag;
        const auto evaluated = state.update(sample);
        const bool fits_during_drag = timing == CollisionTiming::Continuous ||
                                      (timing == CollisionTiming::Adaptive &&
                                       shape == CollisionShape::Primitive);
        CHECK(evaluated.fit.has_value() == fits_during_drag);
        CHECK(!evaluated.move);
        CHECK(!evaluated.clear);
        if (evaluated.fit) {
          CHECK(evaluated.fit->kind == (shape == CollisionShape::Complex ?
                                            CollisionFit::PreviewComplex : CollisionFit::ResizePrimitive));
          CHECK(state.is_current(*evaluated.fit));
        }

        sample.revision++;
        sample.source = CollisionSource::AccurateFinal;
        const auto final = state.update(sample);
        CHECK(final.move);
        CHECK(!final.clear);
        CHECK(final.cancel_fit == fits_during_drag);
        if (evaluated.fit) CHECK(!state.finish(*evaluated.fit, true));
        CHECK(final.fit.has_value() == (timing != CollisionTiming::Manual));
        if (final.fit) {
          CHECK(final.fit->revision == sample.revision);
          CHECK(final.fit->kind == (shape == CollisionShape::Complex ?
                                        CollisionFit::PreviewComplex : CollisionFit::ResizePrimitive));
          CHECK(state.finish(*final.fit, true));
          check_no_collision_action(state.update(sample));
        }
      }
    }
  });

  test("Old collision settings default to Adaptive and an authored primitive keeps its size", [] {
    CollisionTimingState state;
    CollisionUpdate legacy;
    legacy.revision = 1;
    legacy.shape = CollisionShape::Complex;
    legacy.source = CollisionSource::AccurateDrag;
    legacy.geometry_changed = true;
    CHECK(legacy.timing == CollisionTiming::Adaptive);
    check_no_collision_action(state.update(legacy));
    legacy.source = CollisionSource::AccurateFinal;
    CHECK(state.update(legacy).fit.has_value());

    for (const auto timing : {CollisionTiming::Adaptive, CollisionTiming::Continuous,
                              CollisionTiming::Manual}) {
      CollisionTimingState authored;
      auto sample = timing_sample(10, timing, CollisionShape::AuthoredPrimitive,
                                  CollisionSource::AccurateFinal);
      sample.pose_changed = sample.geometry_changed = sample.regenerate = true;
      const auto actions = authored.update(sample);
      CHECK(actions.move);
      CHECK(!actions.clear);
      CHECK(!actions.fit);
      CHECK(!authored.stale());
    }
  });

  test("Manual collision changes only after regeneration from evaluated geometry is applied", [] {
    CollisionTimingState state;
    auto sample = timing_sample(10, CollisionTiming::Manual, CollisionShape::Complex,
                                CollisionSource::Simplified);
    sample.geometry_changed = sample.regenerate = true;
    check_no_collision_action(state.update(sample));
    CHECK(state.stale());

    sample.source = CollisionSource::AccurateFinal;
    sample.regenerate = false;
    check_no_collision_action(state.update(sample));
    CHECK(state.stale());

    sample.regenerate = true;
    const auto preview = state.update(sample);
    CHECK(preview.fit.has_value());
    if (!preview.fit) return;
    CHECK(preview.fit->kind == CollisionFit::PreviewComplex);
    CHECK(state.is_current(*preview.fit));
    CHECK(state.stale());
    check_no_collision_action(state.update(sample));
    CHECK(state.finish(*preview.fit, true));
    CHECK(!state.stale());
    CHECK(!state.is_current(*preview.fit));
    check_no_collision_action(state.update(sample));
  });

  test("Disabled or removed collision clears immediately and late results cannot restore it", [] {
    for (const auto unavailable : {CollisionShape::Disabled, CollisionShape::Absent}) {
      CollisionTimingState state;
      auto sample = timing_sample(10, CollisionTiming::Continuous, CollisionShape::Complex,
                                  CollisionSource::AccurateDrag);
      sample.geometry_changed = true;
      const auto in_flight = state.update(sample);
      CHECK(in_flight.fit.has_value());
      if (!in_flight.fit) continue;

      auto stale_retirement = sample;
      stale_retirement.revision--;
      stale_retirement.shape = unavailable;
      check_no_collision_action(state.update(stale_retirement));
      CHECK(state.is_current(*in_flight.fit));

      auto retirement = sample;
      retirement.shape = unavailable;
      retirement.pose_changed = retirement.regenerate = true;
      const auto cleared = state.update(retirement);
      CHECK(cleared.clear);
      CHECK(cleared.cancel_fit);
      CHECK(!cleared.move);
      CHECK(!cleared.fit);
      CHECK(!state.finish(*in_flight.fit, true));
      check_no_collision_action(state.update(retirement));
      check_no_collision_action(state.update(sample));

      sample.revision++;
      sample.source = CollisionSource::Simplified;
      check_no_collision_action(state.update(sample));
      sample.source = CollisionSource::AccurateFinal;
      const auto reenabled = state.update(sample);
      CHECK(reenabled.fit.has_value());
      if (!reenabled.fit) continue;
      CHECK(reenabled.fit->revision == sample.revision);
      CHECK(!state.finish(*in_flight.fit, false));
      CHECK(state.finish(*reenabled.fit, true));
    }
  });

  test("Cancelling an evaluated drag drops its fit and preserves the last applied collision", [] {
    CollisionTimingState state;
    auto sample = timing_sample(10, CollisionTiming::Continuous, CollisionShape::Complex,
                                CollisionSource::AccurateDrag);
    sample.geometry_changed = true;
    const auto first = state.update(sample);
    CHECK(first.fit.has_value());
    if (!first.fit) return;

    auto cancelled = sample;
    cancelled.source = CollisionSource::Cancelled;
    const auto cancellation = state.update(cancelled);
    CHECK(cancellation.cancel_fit);
    CHECK(!cancellation.clear);
    CHECK(!cancellation.fit);
    CHECK(!state.finish(*first.fit, true));
    check_no_collision_action(state.update(sample));

    sample.revision++;
    sample.source = CollisionSource::AccurateFinal;
    sample.geometry_changed = false;
    check_no_collision_action(state.update(sample));
    sample.revision++;
    sample.geometry_changed = true;
    const auto next = state.update(sample);
    CHECK(next.fit.has_value());
    if (next.fit) CHECK(state.finish(*next.fit, true));
  });

  test("A failed fit can retry once requested and earlier results cannot complete the retry", [] {
    CollisionTimingState state;
    auto sample = timing_sample(10, CollisionTiming::Adaptive, CollisionShape::Complex,
                                CollisionSource::AccurateFinal);
    sample.geometry_changed = true;
    const auto first = state.update(sample);
    CHECK(first.fit.has_value());
    if (!first.fit) return;
    CHECK(state.finish(*first.fit, false));
    check_no_collision_action(state.update(sample));

    sample.retry = true;
    const auto retry = state.update(sample);
    CHECK(retry.fit.has_value());
    if (!retry.fit) return;
    CHECK(retry.fit->revision == first.fit->revision);
    CHECK(retry.fit->ticket != first.fit->ticket);
    CHECK(!state.finish(*first.fit, true));
    CHECK(!state.finish(*first.fit, false));

    auto stale = sample;
    stale.revision--;
    stale.pose_changed = true;
    stale.regenerate = true;
    check_no_collision_action(state.update(stale));
    CHECK(state.finish(*retry.fit, true));
    check_no_collision_action(state.update(sample));
  });
}

// The editor integration group runs these against the joined headless editor.
void test_a126_physics_controller() {
  test("collision timing: in-place deformation updates a fitted box and respects Manual", [] {
    Editor ed;
    ed.init_headless(800, 500);
    ed.command("create Cube");
    ed.step_frame_headless();
    auto *owner = ed.selected_object();
    CHECK(owner && owner->get<MeshFilter>());
    if (!owner || !owner->get<MeshFilter>()) return;
    auto *box = owner->get<ColliderComponent>();
    if (!box) box = owner->add<ColliderComponent>();
    box->fit = true;
    ed.commit_change("Fit box");
    ed.step_frame_headless();
    const auto width = box->size.x;
    auto &mesh = owner->get<MeshFilter>()->mesh;
    mesh_make_mutable(mesh);
    ed.step_frame_headless();
    for (auto &p : mesh->positions) p.x *= 2;
    ++mesh->deform_version;
    ed.commit_change("Stretch box");
    ed.step_frame_headless();
    CHECK_NEAR(box->size.x, 2 * width, 1e-5);
    box->collision_timing = 2;
    for (auto &p : mesh->positions) p.x *= 2;
    ++mesh->deform_version;
    ed.commit_change("Stretch with Manual");
    ed.step_frame_headless();
    CHECK_NEAR(box->size.x, 2 * width, 1e-5);
    CHECK(ed.auto_colliders().collision_stale(owner->id));
    const auto serialized = save_scene_text(ed.scene());
    Scene reopened;
    std::string error;
    CHECK(load_scene_text(serialized, reopened, error));
    auto *copy = reopened.find(owner->id);
    CHECK(copy && copy->get<ColliderComponent>());
    if (copy && copy->get<ColliderComponent>()) {
      const auto &saved = *copy->get<ColliderComponent>();
      CHECK(saved.collision_timing == 2 && saved.fitted_shape == 0);
      CHECK(saved.fitted_dimensions == saved.size);
    }
    box->enabled = false;
    ed.commit_change("Disable box");
    ed.step_frame_headless();
    box->enabled = true;
    ed.commit_change("Enable box");
    ed.step_frame_headless();
    CHECK(ed.auto_colliders().collision_stale(owner->id));
    box->fit = true;
    ed.commit_change("Regenerate box");
    ed.step_frame_headless();
    CHECK_NEAR(box->size.x, 4 * width, 1e-5);
    CHECK(!ed.auto_colliders().collision_stale(owner->id));
  });
  test("collision timing: cancelling an unapplied refit keeps Manual stale across unrelated commits", [] {
    Editor ed;
    ed.init_headless(800, 500);
    ed.command("create Cube");
    ed.step_frame_headless();
    auto *owner = ed.selected_object();
    CHECK(owner && owner->get<MeshFilter>());
    if (!owner || !owner->get<MeshFilter>()) return;
    const auto id = owner->id;
    auto &controller = ed.auto_colliders();
    CHECK(controller.preview(ed, id));
    for (int frame = 0; frame < 1000 && controller.busy(); ++frame) ed.step_frame_headless();
    CHECK(controller.apply(ed));
    auto *saved = owner->get<CompoundColliderComponent>();
    CHECK(saved);
    if (!saved) return;
    const auto data = saved->data;
    ed.step_frame_headless();
    auto &mesh = owner->get<MeshFilter>()->mesh;
    mesh_make_mutable(mesh);
    for (auto &p : mesh->positions) p.x *= 2;
    mesh->touch();
    ed.commit_change("Stretch the fitted mesh");
    for (int frame = 0; frame < 1000 && !controller.pending(id); ++frame) ed.step_frame_headless();
    CHECK(controller.pending(id));
    CHECK(controller.set_timing(ed, id, 2));
    ed.step_frame_headless();
    CHECK(controller.collision_stale(id));
    ed.scene().create("Unrelated object");
    ed.commit_change("Add another object");
    ed.step_frame_headless();
    CHECK(controller.collision_stale(id));
    CHECK(saved->data == data && !controller.pending(id));
  });
}
