// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/editor/ll125/ll125_diagnostics.h"
#include "../../src/scene/ll125/ll125_protocol.h"
#include "../../src/scene/ll125/ll125_radiometry.h"
#include "../../src/scene/ll125/ll125_surface.h"
#include "../../src/scene/ll125/ll125_look.h"

namespace {
using namespace bl::ll125;

Offer destination() {
    return parse_offer(R"({"t":"client","ll125":"1|peer|ready|materials=1,lights=1,probes=1,look=1"})");
}

DiagnosticRequest applied(const char *feature) {
    DiagnosticRequest r;
    r.object = "v1/house/room/i1/wall";
    r.feature = feature;
    r.observed = Compatibility::Exact;
    return r;
}

bool has_status(const std::vector<DiagnosticRow> &rows, Compatibility status) {
    return rows.size() == 1 && rows[0].status == status &&
           rows[0].green() == (status == Compatibility::Exact);
}
} // namespace

void run_ll125_1086_tests() {
    using namespace bl::ll125;
    constexpr auto profile = LookProfile::UnityHdrp;
    test("Live Link report preserves each object and only verified exact results are green", [=] {
        std::vector<DiagnosticRequest> requests;
        for (auto outcome : {Compatibility::Exact, Compatibility::Converted, Compatibility::Approximated,
                             Compatibility::Skipped, Compatibility::Blocked, Compatibility::Untested}) {
            auto r = applied("materials");
            r.object += std::to_string(requests.size());
            r.observed = outcome;
            requests.push_back(r);
        }
        auto rows = diagnose(destination(), profile, true, requests);
        CHECK(rows.size() == requests.size());
        if (rows.size() != requests.size()) return;
        for (size_t i = 0; i < rows.size(); ++i) {
            CHECK(rows[i].profile == profile);
            CHECK(rows[i].object == requests[i].object);
            CHECK(rows[i].feature == requests[i].feature);
            CHECK(rows[i].status == requests[i].observed);
            CHECK(rows[i].green() == (i == 0));
        }
    });

    test("Live Link renderer and missing map repairs clear independently", [=] {
        auto r = applied("materials");
        auto renderer = diagnose(destination(), profile, false, {r});
        r.missing_map = true;
        auto both = diagnose(destination(), profile, false, {r});
        auto map = diagnose(destination(), profile, true, {r});
        for (const auto *rows : {&renderer, &map, &both}) {
            CHECK(has_status(*rows, Compatibility::Blocked));
            if (rows->empty()) return;
            CHECK(!rows->front().remedies.empty());
        }
        const auto &actions = both.front().remedies;
        CHECK(actions.size() >= 2);
        const auto report = export_diagnostics(both);
        CHECK(report.find("Unity HDRP | materials | Blocked") != std::string::npos);
        for (const auto &action : actions)
            CHECK(!action.empty() && report.find(action) != std::string::npos);
        for (const auto *rows : {&renderer, &map}) {
            const auto &other = rows == &renderer ? map.front().remedies : renderer.front().remedies;
            bool distinct = false;
            for (const auto &action : rows->front().remedies)
                if (std::find(other.begin(), other.end(), action) == other.end() &&
                    std::find(actions.begin(), actions.end(), action) != actions.end())
                    distinct = true;
            CHECK(distinct);
        }
        r.missing_map = false;
        CHECK(has_status(diagnose(destination(), profile, true, {r}), Compatibility::Exact));
        CHECK(has_status(both, Compatibility::Blocked));
    });

    test("Live Link refuses stale successes and an offer alone proves no application", [=] {
        DiagnosticRequest r;
        r.feature = "materials";
        CHECK(has_status(diagnose(destination(), profile, true, {r}), Compatibility::Untested));
        r = applied("materials");
        auto busy = destination();
        busy.ready = false;
        for (const auto &peer : {Offer{}, busy})
            CHECK(has_status(diagnose(peer, profile, true, {r}), Compatibility::Blocked));
        CHECK(has_status(diagnose(destination(), LookProfile::Unknown, true, {r}), Compatibility::Blocked));
        r.version = 2;
        CHECK(has_status(diagnose(destination(), profile, true, {r}), Compatibility::Blocked));
        r = applied("absent");
        CHECK(has_status(diagnose(destination(), profile, true, {r}), Compatibility::Blocked));
    });

    test("Live Link discloses assumed units and probes without captures", [=] {
        auto r = applied("lights");
        LightSpec light;
        light.intensity = 100;
        r.light = &light;
        CHECK(has_status(diagnose(destination(), profile, true, {r}), Compatibility::Blocked));
        light.assumed_unit = LightUnit::Candela;
        CHECK(has_status(diagnose(destination(), profile, true, {r}), Compatibility::Approximated));
        r = applied("probes");
        ProbeSpec probe;
        probe.revision = 1;
        r.probe = &probe;
        CHECK(has_status(diagnose(destination(), profile, true, {r}), Compatibility::Skipped));
    });

    test("Live Link respects local overrides, rejects invalid surfaces and checks profile routes", [=] {
        auto r = applied("materials");
        r.local_override = true;
        CHECK(has_status(diagnose(destination(), profile, true, {r}), Compatibility::Skipped));
        r.local_override = false;
        bl::ll125::Surface surface;
        surface.map(bl::ll125::Channel::Metallic).srgb = true;
        r.surface = &surface;
        CHECK(has_status(diagnose(destination(), profile, true, {r}), Compatibility::Blocked));
        r = applied("look");
        r.look = LookFeature::ContactShadows;
        auto unsupported = diagnose(destination(), LookProfile::UnityBuiltin, true, {r});
        CHECK(unsupported.size() == 1 && !unsupported[0].green() && !unsupported[0].remedies.empty());
        CHECK(has_status(diagnose(destination(), profile, true, {r}), Compatibility::Exact));
    });

    test("Live Link exported diagnostics exclude private paths and arbitrary text", [=] {
        auto r = applied("privateFeature");
        r.object = R"(C:\Users\privateUser\scene)";
        auto peer = destination();
        peer.ready = false;
        peer.reason = "/home/privateName/project";
        auto rows = diagnose(peer, profile, true, {r});
        if (rows.empty()) { CHECK(false); return; }
        rows[0].remedies.push_back("/Users/privatePath/map");
        auto report = export_diagnostics(rows);
        CHECK(!report.empty());
        CHECK(report == export_diagnostics(rows));
        CHECK(report.find("private") == std::string::npos);
        CHECK(report.find(compatibility_name(Compatibility::Blocked)) != std::string::npos);
    });
}
