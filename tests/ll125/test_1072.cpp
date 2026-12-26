// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/editor/ll125/ll125_delta.h"

namespace {

using namespace bl::ll125;

IdentityUpdate chair(const char *instance = "i1")
{
  return {{"house", "room", instance, "chair"}, "blendity", "mesh7", 1, false};
}

DeltaFields evaluated_chair()
{
  DeltaFields fields;
  fields.mesh = 11;
  fields.transform = 12;
  fields.uv = 13;
  fields.shader = 14;
  fields.image = 15;
  fields.collider = 16;
  fields.lighting = 17;
  fields.contributes_gi = true;
  return fields;
}

constexpr unsigned full_binding = DeltaAsset | DeltaMesh | DeltaTransform | DeltaUv |
                                  DeltaShader | DeltaImage | DeltaCollider | DeltaLighting | DeltaGi;

void check_idle(const SceneDelta &delta, IdentityResult result)
{
  CHECK(delta.result == result);
  CHECK(delta.changed == 0);
  CHECK(delta.invalidated == 0);
  CHECK(delta.previous_asset.empty());
}

}  // namespace

void run_ll125_1072_tests()
{
  using namespace bl::ll125;

  test("Live Link first observation sends only present chair fields", [] {
    DeltaTracker tracker("house", "blendity");
    IdentityUpdate id = chair();
    DeltaFields fields;
    fields.mesh = 11;
    fields.transform = 12;

    const SceneDelta first = tracker.apply(id, fields);
    CHECK(first.result == IdentityResult::Applied);
    CHECK(first.changed == (DeltaAsset | DeltaMesh | DeltaTransform));
    CHECK(first.previous_asset.empty());
    check_idle(tracker.apply(id, fields), IdentityResult::Replay);
    ++id.revision;
    check_idle(tracker.apply(id, fields), IdentityResult::Applied);
  });

  test("Live Link moving a baked chair sends only its transform and dirties the bake", [] {
    DeltaTracker tracker("house", "blendity");
    IdentityUpdate id = chair();
    DeltaFields fields = evaluated_chair();
    CHECK(tracker.apply(id, fields).changed == full_binding);

    ++id.revision;
    ++fields.transform;
    const SceneDelta moved = tracker.apply(id, fields);
    CHECK(moved.result == IdentityResult::Applied);
    CHECK(moved.changed == DeltaTransform);
    CHECK(moved.invalidated == (DeltaPlacement | DeltaBake));
    CHECK(moved.previous_asset.empty());
  });

  test("Live Link moving a dynamic chair leaves baked lighting alone", [] {
    DeltaTracker tracker("house", "blendity");
    IdentityUpdate id = chair();
    DeltaFields fields = evaluated_chair();
    fields.contributes_gi = false;
    CHECK(tracker.apply(id, fields).result == IdentityResult::Applied);

    ++id.revision;
    ++fields.transform;
    const SceneDelta moved = tracker.apply(id, fields);
    CHECK(moved.result == IdentityResult::Applied);
    CHECK(moved.changed == DeltaTransform);
    CHECK(moved.invalidated == DeltaPlacement);
  });

  struct FieldCase {
    const char *name;
    std::uint64_t DeltaFields::*field;
    unsigned changed;
    unsigned required_invalidations;
  };
  const FieldCase cases[] = {
      {"Live Link mesh edits and removal dirty bake mapping and collision fit", &DeltaFields::mesh,
       DeltaMesh, DeltaMapping | DeltaFit},
      {"Live Link UV edits and removal dirty bake mapping", &DeltaFields::uv, DeltaUv, DeltaMapping},
      {"Live Link shader edits and removal report only shader data", &DeltaFields::shader, DeltaShader, 0},
      {"Live Link image edits and removal report only image data", &DeltaFields::image, DeltaImage, 0},
      {"Live Link collider edits and removal report only collider data", &DeltaFields::collider, DeltaCollider, 0},
      {"Live Link lighting edits and removal report only lighting data", &DeltaFields::lighting, DeltaLighting, 0},
  };
  for (const FieldCase &field_case : cases) {
    test(field_case.name, [&] {
      DeltaTracker tracker("house", "blendity");
      IdentityUpdate id = chair();
      DeltaFields fields = evaluated_chair();
      CHECK(tracker.apply(id, fields).result == IdentityResult::Applied);

      // Change only the evaluated field, then remove it from the same binding.
      for (const std::uint64_t signature : {99ull, 0ull}) {
        ++id.revision;
        fields.*field_case.field = signature;
        const SceneDelta delta = tracker.apply(id, fields);
        CHECK(delta.result == IdentityResult::Applied);
        CHECK(delta.changed == field_case.changed);
        if (field_case.required_invalidations) {
          CHECK((delta.invalidated & field_case.required_invalidations) == field_case.required_invalidations);
        }
        CHECK(delta.previous_asset.empty());
      }
      check_idle(tracker.apply(id, fields), IdentityResult::Replay);
    });
  }

  test("Live Link changing GI participation updates the bake in both directions", [] {
    DeltaTracker tracker("house", "blendity");
    IdentityUpdate id = chair();
    DeltaFields fields = evaluated_chair();
    CHECK(tracker.apply(id, fields).result == IdentityResult::Applied);

    for (const bool contributes_gi : {false, true}) {
      ++id.revision;
      fields.contributes_gi = contributes_gi;
      const SceneDelta delta = tracker.apply(id, fields);
      CHECK(delta.result == IdentityResult::Applied);
      CHECK(delta.changed == DeltaGi);
      CHECK(delta.invalidated == DeltaBake);
    }
  });

  test("Live Link relinking one chair refreshes that binding and leaves its duplicate alone", [] {
    DeltaTracker tracker("house", "blendity");
    IdentityUpdate original = chair();
    IdentityUpdate duplicate = chair("i2");
    const DeltaFields fields = evaluated_chair();
    CHECK(tracker.apply(original, fields).changed == full_binding);
    CHECK(tracker.apply(duplicate, fields).changed == full_binding);

    ++original.revision;
    original.asset = "mesh8";
    const SceneDelta relink = tracker.apply(original, fields);
    CHECK(relink.result == IdentityResult::Applied);
    CHECK(relink.changed == (DeltaAsset | DeltaMesh | DeltaUv));
    CHECK(relink.previous_asset == "mesh7");
    CHECK((relink.invalidated & (DeltaMapping | DeltaFit)) == (DeltaMapping | DeltaFit));

    ++duplicate.revision;
    check_idle(tracker.apply(duplicate, fields), IdentityResult::Applied);
    check_idle(tracker.apply(original, fields), IdentityResult::Replay);
  });

  test("Live Link rejects foreign and conflicting edits without advancing the chair baseline", [] {
    DeltaTracker tracker("house", "blendity");
    IdentityUpdate id = chair();
    id.revision = 4;
    const DeltaFields fields = evaluated_chair();
    CHECK(tracker.apply(id, fields).result == IdentityResult::Applied);

    DeltaFields moved = fields;
    ++moved.transform;
    IdentityUpdate invalid = id;
    invalid.revision = 100;
    invalid.owner = "foreign";
    check_idle(tracker.apply(invalid, moved), IdentityResult::Rejected);

    invalid = id;
    invalid.key.scene = "other_house";
    check_idle(tracker.apply(invalid, moved), IdentityResult::Rejected);

    invalid = id;
    --invalid.revision;
    check_idle(tracker.apply(invalid, moved), IdentityResult::Rejected);

    invalid = id;
    invalid.asset = "mesh8";
    check_idle(tracker.apply(invalid, fields), IdentityResult::Rejected);
    check_idle(tracker.apply(id, moved), IdentityResult::Rejected);
    check_idle(tracker.apply(id, fields), IdentityResult::Replay);

    ++id.revision;
    const SceneDelta accepted = tracker.apply(id, moved);
    CHECK(accepted.result == IdentityResult::Applied);
    CHECK(accepted.changed == DeltaTransform);
    CHECK(accepted.invalidated == (DeltaPlacement | DeltaBake));
  });

  test("Live Link deletion retires the chair binding and only explicit undo resurrects it", [] {
    DeltaTracker tracker("house", "blendity");
    IdentityUpdate id = chair();
    const DeltaFields fields = evaluated_chair();
    CHECK(tracker.apply(id, fields).changed == full_binding);

    IdentityUpdate deleted = id;
    ++deleted.revision;
    deleted.tombstone = true;
    const SceneDelta retired = tracker.apply(deleted, {});
    CHECK(retired.result == IdentityResult::Applied);
    CHECK(retired.changed == DeltaDelete);
    CHECK(retired.previous_asset == "mesh7");
    check_idle(tracker.apply(deleted, {}), IdentityResult::Replay);

    // The replacement carries the same name and signatures but owns a fresh binding.
    const IdentityUpdate replacement = chair("replacement");
    const SceneDelta fresh = tracker.apply(replacement, fields);
    CHECK(fresh.result == IdentityResult::Applied);
    CHECK(fresh.changed == full_binding);
    CHECK(fresh.previous_asset.empty());

    check_idle(tracker.apply(id, fields, true), IdentityResult::Rejected);
    id.revision = deleted.revision + 1;
    check_idle(tracker.apply(id, fields), IdentityResult::Rejected);
    const SceneDelta undone = tracker.apply(id, fields, true);
    CHECK(undone.result == IdentityResult::Applied);
    CHECK(undone.changed == full_binding);
    CHECK(undone.previous_asset.empty());
    check_idle(tracker.apply(replacement, fields), IdentityResult::Replay);
  });

  test("Live Link cold deletion invalidates persisted work only once", [] {
    DeltaTracker tracker("house", "blendity");
    IdentityUpdate deleted = chair();
    deleted.tombstone = true;
    check_idle(tracker.apply(deleted, evaluated_chair()), IdentityResult::Rejected);
    const SceneDelta cold = tracker.apply(deleted, {});
    CHECK(cold.result == IdentityResult::Applied);
    CHECK(cold.changed == DeltaDelete);
    CHECK(cold.invalidated == (DeltaPlacement | DeltaBake | DeltaMapping | DeltaFit));
    CHECK(cold.previous_asset.empty());
    ++deleted.revision;
    check_idle(tracker.apply(deleted, {}), IdentityResult::Applied);
  });

  test("Live Link reconnect sends a full chair binding again", [] {
    DeltaTracker tracker("house", "blendity");
    IdentityUpdate id = chair();
    const DeltaFields fields = evaluated_chair();
    CHECK(tracker.apply(id, fields).changed == full_binding);
    ++id.revision;
    check_idle(tracker.apply(id, fields), IdentityResult::Applied);

    DeltaTracker reconnected("house", "blendity");
    const SceneDelta first = reconnected.apply(id, fields);
    CHECK(first.result == IdentityResult::Applied);
    CHECK(first.changed == full_binding);
    CHECK(first.previous_asset.empty());
    check_idle(tracker.apply(id, fields), IdentityResult::Replay);
  });
}
