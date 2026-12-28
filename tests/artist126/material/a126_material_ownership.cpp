// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/material/a126_material_ownership.h"

void test_a126_material_ownership() {
  using namespace bl::artist126::material;
  test("Only a verified unchanged placeholder accepts a textured repair", [] {
    const NativeSlot original{Origin::LegacyPlaceholder, "project/room/42/top", "standard", "standard",
                              3, false, false, true};
    Replacement next{original.binding, "paint", 4, true, true};
    int calls = 0;
    auto apply = [&] { ++calls; return true; };
    auto slot = original;
    for (auto origin : {Origin::Unknown, Origin::Artist}) {
      slot.origin = origin;
      CHECK(!replace_generated(slot, next, apply));
    }
    slot = original;
    slot.observed = "custom";
    CHECK(!replace_generated(slot, next, apply));
    slot = original;
    slot.external = true;
    CHECK(!replace_generated(slot, next, apply));
    slot = original;
    slot.empty = false;
    CHECK(!replace_generated(slot, next, apply));
    slot = original;
    next.textured = false;
    CHECK(!replace_generated(slot, next, apply));
    next.textured = true;
    auto invalid = next;
    invalid.valid = false;
    CHECK(!replace_generated(slot, invalid, apply));
    invalid = next;
    invalid.binding = "another-project/room/42/top";
    CHECK(!replace_generated(slot, invalid, apply));
    invalid = next;
    invalid.revision = 2;
    CHECK(!replace_generated(slot, invalid, apply));
    int cancelled = 0;
    CHECK(!replace_generated(slot, next, [&] { ++cancelled; return false; }));
    CHECK(cancelled == 1);
    CHECK(slot.origin == original.origin && slot.binding == original.binding);
    CHECK(slot.observed == original.observed && slot.installed == original.installed);
    CHECK(slot.empty == original.empty && slot.overridden == original.overridden && slot.external == original.external);
    CHECK(calls == 0 && slot.revision == 3);
    CHECK(replace_generated(slot, next, apply));
    CHECK(slot.origin == Origin::Generated && slot.observed == next.fingerprint && !slot.empty);
    CHECK(!replace_generated(slot, next, apply));
    next.revision++;
    slot.overridden = true;
    CHECK(!replace_generated(slot, next, apply));
    CHECK(calls == 1 && slot.installed == "paint" && slot.revision == 4);
  });
}
