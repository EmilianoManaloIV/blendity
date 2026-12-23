// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/editor/ll125/ll125_routing.h"

namespace {
using namespace bl::ll125;

BakeRequest ready_target()
{
    BakeRequest r;
    r.ready = r.static_gi = r.uv2 = r.atlas = r.shader = r.composition = r.current = true;
    r.width = 2048;
    r.height = 1;
    r.native = r.durable = r.source = true;
    r.native_ms = 400;
    r.source_ms = 800;
    return r;
}

void expect_route(const BakeRequest &r, BakeRoute route, bool suppress = false)
{
    const auto plan = plan_bake(r);
    CHECK(plan.route == route);
    CHECK(!plan.reason.empty());
    CHECK(plan.suppress_direct == suppress);
    CHECK(plan.estimate_ms == (route == BakeRoute::Destination ? 400u :
                               route == BakeRoute::Source ? 800u : 0u));
}

BakeRequest native_request()
{
    auto r = ready_target();
    r.mode = BakeMode::Destination;
    return r;
}

constexpr BakeApproval manual{BakeStart::Manual};
constexpr BakeApproval dirty{BakeStart::Debounced, true, true};
} // namespace

void run_ll125_1077_tests()
{
    using namespace bl::ll125;
    test("Automatic preserves local lighting and prefers current pages over native work", [] {
        auto r = ready_target();
        expect_route(r, BakeRoute::Import);
        r.current = false;
        expect_route(r, BakeRoute::Destination);
        r.durable = false;
        expect_route(r, BakeRoute::Lights);
        r.durable = true;
        r.native = false;
        expect_route(r, BakeRoute::Lights);
        r = ready_target();
        r.protected_bake = true;
        for (auto mode : {BakeMode::Automatic, BakeMode::Destination, BakeMode::Blendity}) {
            r.mode = mode;
            r.replace_confirmed = false;
            expect_route(r, BakeRoute::Keep);
            r.replace_confirmed = true;
            expect_route(r, mode == BakeMode::Automatic ? BakeRoute::Keep :
                            mode == BakeMode::Destination ? BakeRoute::Destination : BakeRoute::Import);
            BakeJob job;
            CHECK(!job.start(1, r, dirty));
        }
        r.mode = BakeMode::Lights;
        expect_route(r, BakeRoute::Lights);
        r.ready = false;
        for (auto mode : {BakeMode::Automatic, BakeMode::Destination, BakeMode::Blendity, BakeMode::Lights}) {
            r.mode = mode;
            expect_route(r, BakeRoute::Keep);
        }
    });

    test("Explicit bakes respect the selected engine and receiver prerequisites", [] {
        auto r = native_request();
        expect_route(r, BakeRoute::Destination);
        r.native = false;
        expect_route(r, BakeRoute::Lights);
        r.mode = BakeMode::Blendity;
        r.native = true;
        r.current = false;
        expect_route(r, BakeRoute::Source);
        BakeJob job;
        CHECK(!job.start(1, r, dirty));
        CHECK(job.start(2, r, manual));
        r.source = false;
        expect_route(r, BakeRoute::Lights);
        for (auto mode : {BakeMode::Automatic, BakeMode::Destination, BakeMode::Blendity}) {
            r = ready_target();
            r.mode = mode;
            r.static_gi = false;
            expect_route(r, BakeRoute::Lights);
            r.static_gi = true;
            r.uv2 = false;
            expect_route(r, BakeRoute::Lights);
        }
    });

    test("Incompatible pages never suppress live lights or echo to the sender", [] {
        auto r = ready_target();
        r.flags = 7;
        expect_route(r, BakeRoute::Destination);
        r.native = false;
        r.direction = true;
        expect_route(r, BakeRoute::Lights);
        r.mask = true;
        r.direction = false;
        expect_route(r, BakeRoute::Lights);
        r.direction = true;
        expect_route(r, BakeRoute::Import, true);
        r.composition = false;
        expect_route(r, BakeRoute::Lights);
        r.composition = true;
        r.flags = 3;
        expect_route(r, BakeRoute::Import);
        r.flags = 8;
        expect_route(r, BakeRoute::Lights);
        r.flags = 4;
        r.width = 2049;
        expect_route(r, BakeRoute::Lights);
        r.width = 1;
        r.height = 0;
        expect_route(r, BakeRoute::Lights);
        r.height = 1;
        r.origin_echo = true;
        expect_route(r, BakeRoute::Lights);
        r.mode = BakeMode::Blendity;
        expect_route(r, BakeRoute::Lights);
        r.origin_echo = false;
        r.shader = false;
        expect_route(r, BakeRoute::Lights);
        r.shader = true;
        r.atlas = false;
        expect_route(r, BakeRoute::Lights);
    });

    test("Native work needs consent and a validated replacement before switching lighting", [] {
        BakeJob job({41, false, true});
        auto r = ready_target();
        CHECK(!job.start(1, r, manual));
        r.current = false;
        expect_route(r, BakeRoute::Destination);
        CHECK(!job.start(1, r, {}));
        CHECK(!job.start(1, r, {BakeStart::Debounced, false, true}));
        CHECK(!job.start(1, r, {BakeStart::Debounced, true, false}));
        CHECK(!job.start(0, r, manual));
        CHECK(job.phase() == BakePhase::Idle && !job.active());
        CHECK(job.start(1, r, dirty));
        CHECK(!job.start(2, r, manual));
        CHECK(job.progress(1, 60));
        CHECK(!job.progress(1, 59));
        CHECK(!job.progress(1, 101));
        CHECK(job.percent() == 60 && job.phase() == BakePhase::Running);
        CHECK(!job.validate(1, 42));
        CHECK(job.progress(1, 100));
        int swaps = 0;
        auto swap = [&](uint64_t asset) { ++swaps; return asset == 42; };
        CHECK(job.phase() == BakePhase::Validating);
        CHECK(!job.commit(1, swap));
        CHECK(job.validate(1, 42));
        CHECK(job.phase() == BakePhase::Staged && job.active());
        CHECK(job.result().asset == 41 && swaps == 0);
        CHECK(job.commit(1, swap));
        CHECK(!job.commit(1, swap));
        CHECK(swaps == 1 && job.phase() == BakePhase::Complete && !job.active());
        CHECK(job.result().asset == 42 && job.result().visible && !job.result().stale);
    });

    test("Interrupted replacements keep the old bake and late callbacks cannot hijack a retry", [] {
        for (auto cause : {BakePhase::Cancelled, BakePhase::TimedOut, BakePhase::Disconnected}) {
            BakeJob job({41, false, true});
            const auto r = native_request();
            CHECK(job.start(10, r, manual));
            CHECK(job.progress(10, 100));
            CHECK(job.validate(10, 42));
            CHECK(job.stop(10, cause));
            CHECK(job.phase() == cause && !job.active());
            int swaps = 0;
            auto swap = [&](uint64_t asset) { ++swaps; return asset == 43; };
            CHECK(!job.commit(10, swap));
            CHECK(job.result().asset == 41 && job.result().visible && !job.result().stale);
            CHECK(!job.start(10, r, manual));
            CHECK(!job.start(9, r, manual));
            CHECK(job.start(11, r, manual));
            CHECK(!job.stop(10, cause));
            CHECK(!job.progress(10, 100));
            CHECK(job.percent() == 0);
            CHECK(job.progress(11, 100));
            CHECK(!job.validate(10, 42));
            CHECK(job.validate(11, 43));
            CHECK(!job.commit(10, swap));
            CHECK(swaps == 0 && job.result().asset == 41);
            CHECK(job.commit(11, swap));
            CHECK(swaps == 1 && job.result().asset == 43);
        }
    });

    test("Inspector copies cannot publish cancelled work and moving a bake transfers control once", [] {
        BakeJob job({41, false, true});
        BakeJob view = job;
        CHECK(!view.start(1, native_request(), manual));
        CHECK(job.start(1, native_request(), manual));
        view = job;
        CHECK(!view.progress(1, 100));
        CHECK(job.progress(1, 100));
        view = job;
        CHECK(!view.validate(1, 42));
        CHECK(job.validate(1, 42));
        BakeJob staged = job;
        view = job;
        CHECK(staged.phase() == BakePhase::Staged && staged.id() == 1);
        CHECK(job.stop(1, BakePhase::Cancelled));
        int swaps = 0;
        auto swap = [&](uint64_t asset) { ++swaps; return asset == 43; };
        CHECK(!staged.commit(1, swap));
        CHECK(!view.commit(1, swap));
        BakeJob moved_view = std::move(view);
        CHECK(!moved_view.commit(1, swap));
        CHECK(!staged.stop(1, BakePhase::Cancelled));
        staged.invalidate(false);
        CHECK(staged.result().visible && !staged.result().stale);
        CHECK(job.start(2, native_request(), manual));
        CHECK(job.progress(2, 100));
        CHECK(job.validate(2, 43));
        BakeJob moved = std::move(job);
        BakeJob owner;
        owner = std::move(moved);
        CHECK(!job.commit(2, swap));
        CHECK(!moved.commit(2, swap));
        CHECK(!owner.commit(1, swap));
        CHECK(swaps == 0 && owner.result().asset == 41);
        CHECK(owner.commit(2, swap));
        CHECK(swaps == 1 && owner.result().asset == 43);
    });

    test("Failed validation and failed swaps preserve the last usable lighting", [] {
        BakeJob job({41, false, true});
        for (uint64_t id = 1; id <= 3; ++id) {
            CHECK(job.start(id, native_request(), manual));
            CHECK(job.progress(id, 100));
            if (id == 3) {
                CHECK(job.validate(id, 42));
                CHECK(!job.commit(id, [](uint64_t) { return false; }));
            }
            else {
                CHECK(!job.validate(id, id == 1 ? 0 : 41));
            }
            CHECK(!job.active() && job.phase() == BakePhase::Failed);
            CHECK(job.result().asset == 41 && job.result().visible && !job.result().stale);
        }
    });

    test("Changed inputs mark lighting stale and invalid assignments stay hidden until replaced", [] {
        BakeJob job({41, false, true});
        CHECK(job.start(1, native_request(), manual));
        job.invalidate(true);
        CHECK(job.phase() == BakePhase::Obsolete && !job.progress(1, 100));
        CHECK(job.result().stale && job.result().visible);
        CHECK(job.start(2, native_request(), manual));
        CHECK(job.progress(2, 100));
        CHECK(job.validate(2, 42));
        job.invalidate(false);
        CHECK(!job.commit(2, [](uint64_t) { return true; }));
        job.invalidate(true);
        CHECK(job.result().asset == 41 && job.result().stale && !job.result().visible);
        CHECK(job.start(3, native_request(), manual));
        CHECK(job.progress(3, 100));
        CHECK(job.validate(3, 43));
        CHECK(job.commit(3, [](uint64_t asset) { return asset == 43; }));
        CHECK(job.result().asset == 43 && !job.result().stale && job.result().visible);
    });
}
