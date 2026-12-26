// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/lighting/a126_lighting_timing.h"

void test_a126_lighting_timing() {
  using namespace bl::artist126::lighting;
  const LightingTarget wall{"p1", "b1", "s1", "wall", "mesh"};
  const LightingTarget probe{"p1", "b1", "s1", "probe", "light"};

  test("smart lighting updates cheap work during drags and coalesces expired approvals", [&] {
    CHECK(parse_bake_timing("smart") == BakeTiming::SmartAutomatic);
    CHECK(parse_bake_timing("automatic") == BakeTiming::FullyAutomatic);
    CHECK(parse_bake_timing("manual") == BakeTiming::Manual);
    CHECK(!parse_bake_timing("invalid"));

    BakeQueue queue;
    CHECK(queue.mark_dirty({wall, 8, BakeCost::FullScene}));
    CHECK(queue.mark_dirty({probe, 2, BakeCost::Cheap}));
    auto offer = queue.next(true);
    CHECK(offer && offer->cost == BakeCost::Cheap && !offer->needs_approval && offer->changes.size() == 1);
    if (!offer) return;
    CHECK(queue.start(offer->ticket));
    CHECK(queue.finish(offer->ticket, true));
    CHECK(!queue.next(true));

    offer = queue.next(false);
    CHECK(offer && offer->needs_approval);
    if (!offer) return;
    CHECK(!queue.start(offer->ticket));
    CHECK(queue.mark_dirty({wall, 9, BakeCost::Cheap}));
    CHECK(!queue.start(offer->ticket, true));
    CHECK(!queue.mark_dirty({wall, 8, BakeCost::FullScene}));

    offer = queue.next(false, true);
    CHECK(offer && offer->needs_approval && offer->cost == BakeCost::FullScene);
    if (!offer) return;
    CHECK(offer->changes.size() == 1 && offer->changes.front().revision == 9);
    CHECK(!queue.start(offer->ticket));
    CHECK(queue.start(offer->ticket, true));
    CHECK(queue.finish(offer->ticket, true));
    CHECK(!queue.dirty());
  });

  test("automatic and manual lighting retain dirty work after cancellation and stale completion", [&] {
    BakeQueue queue;
    queue.set_timing(BakeTiming::FullyAutomatic);
    CHECK(queue.mark_dirty({wall, 1, BakeCost::FullScene}));
    auto offer = queue.next(false);
    CHECK(offer && !offer->needs_approval);
    if (!offer) return;
    CHECK(queue.start(offer->ticket));
    CHECK(queue.mark_dirty({probe, 1, BakeCost::Cheap}));
    CHECK(!queue.finish(offer->ticket, true));
    CHECK(queue.dirty());

    queue.set_timing(BakeTiming::Manual);
    CHECK(!queue.next(false));
    offer = queue.next(false, true);
    CHECK(offer && !offer->needs_approval && offer->changes.size() == 2);
    if (!offer) return;
    CHECK(queue.start(offer->ticket));
    CHECK(queue.cancel(offer->ticket));
    CHECK(!queue.finish(offer->ticket, true));
    CHECK(queue.dirty() && !queue.next(false));

    offer = queue.next(false, true);
    if (!offer) return;
    CHECK(queue.start(offer->ticket));
    CHECK(queue.finish(offer->ticket, true));
    CHECK(!queue.dirty());
    CHECK(!queue.mark_dirty({wall, 1, BakeCost::FullScene}));
  });

  test("automatic lighting retries a newer revision after failure or cancellation", [&] {
    for (bool cancel : {false, true}) {
      BakeQueue queue;
      queue.set_timing(BakeTiming::FullyAutomatic);
      CHECK(queue.mark_dirty({wall, 1, BakeCost::Affected}));
      const auto first = queue.next(false);
      CHECK(first && queue.start(first->ticket));
      if (!first) continue;
      CHECK(queue.mark_dirty({wall, 2, BakeCost::Affected}));
      if (cancel) CHECK(queue.cancel(first->ticket));
      else CHECK(!queue.finish(first->ticket, false));
      const auto second = queue.next(false);
      CHECK(second && second->ticket != first->ticket && second->changes.front().revision == 2);
    }
  });
  test("automatic lighting defers full work during an edit and discards superseded results", [&] {
    BakeQueue queue;
    queue.set_timing(BakeTiming::FullyAutomatic);
    CHECK(queue.mark_dirty({wall, 5, BakeCost::FullScene}));
    const auto before_edit = queue.next(false);
    CHECK(before_edit && !before_edit->needs_approval);
    if (!before_edit) return;
    CHECK(!queue.next(true));
    CHECK(!queue.start(before_edit->ticket));

    CHECK(queue.mark_dirty({wall, 6, BakeCost::FullScene}));
    const auto offer = queue.next(false);
    CHECK(offer && !offer->needs_approval && offer->ticket != before_edit->ticket);
    if (!offer) return;
    const auto polled = queue.next(false);
    CHECK(polled && polled->ticket == offer->ticket);
    CHECK(queue.start(offer->ticket));
    CHECK(queue.mark_dirty({wall, 7, BakeCost::Affected}));
    CHECK(!queue.finish(offer->ticket, true));
    const auto retry = queue.next(false);
    CHECK(retry && retry->cost == BakeCost::FullScene && retry->changes.size() == 1 &&
          retry->changes.front().revision == 7);
    if (!retry) return;
    CHECK(queue.start(retry->ticket) && queue.finish(retry->ticket, true));
    CHECK(!queue.dirty());
  });
}
