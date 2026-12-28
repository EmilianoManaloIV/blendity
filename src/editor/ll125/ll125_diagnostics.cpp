// SPDX-License-Identifier: GPL-2.0-or-later
#include "ll125_diagnostics.h"
#include "../../scene/ll125/ll125_radiometry.h"
#include "../../scene/ll125/ll125_surface.h"

#include <iterator>
#include <cstddef>

namespace bl::ll125 {
namespace {

constexpr const char *profiles[] = {
    "Unknown", "Blendity", "Unity Built-in", "Unity URP", "Unity HDRP", "Unreal Lumen",
    "Unreal Static", "Unreal Path", "Godot Forward+", "Godot Mobile", "Godot Compatibility",
    "Blender EEVEE", "Blender Cycles"
};
constexpr const char *effects[] = {
    "Indirect", "Ambient occlusion", "Contact shadows", "Reflections", "Volumetrics",
    "Sky", "Exposure", "Tone mapping", "LUT", "Depth of field", "Motion blur", "Bloom", "Vignette"
};
static_assert(std::size(profiles) == unsigned(LookProfile::BlenderCycles) + 1);
static_assert(std::size(effects) == unsigned(LookFeature::Vignette) + 1);

const char *feature_label(const std::string &feature)
{
    for (auto key : {"lights", "materials", "atlas", "probes", "look", "camera", "lighting",
                     "shadows", "capture", "instances", "colliders", "volumes", "animation"})
        if (feature == key) return key;
    return "Other feature";
}

// Keep advice literal. Neither peer reasons nor object keys are safe to share.
constexpr const char *renderer = "Renderer unavailable. Choose an available profile and verify it.";
constexpr const char *map_missing = "Missing map. Relink the source texture and validate it.";
constexpr const char *legacy = "Extension unavailable. Keep legacy sync or update the bridge.";
constexpr const char *busy = "Peer busy. Wait for a ready connection.";
constexpr const char *unsupported = "Check the advertised feature and bridge version before retrying.";
constexpr const char *light_invalid = "Check the light frame, units, intensity and emitter settings.";
constexpr const char *assumed = "Assumed light unit. Confirm the source intensity unit.";
constexpr const char *surface_invalid = "Check the material version, channel encoding and UV settings.";
constexpr const char *probe_invalid = "Validate the probe bounds and sample revision before retrying.";
constexpr const char *empty_probe = "Probe settings only. Request a local recapture.";
constexpr const char *override_kept = "Local override preserved. Review differences before changing it.";
constexpr const char *verify = "Verify the result on this renderer.";
constexpr const char *converted = "Compare the converted values with the source.";
constexpr const char *approximate = "Compare the approximation with a reference capture.";
constexpr const char *skipped = "Keep local settings and review the skipped feature.";
constexpr const char *blocked = "Check the receiver diagnostics before retrying.";

bool shareable(const std::string &text, const DiagnosticRow &row)
{
    for (auto hint : {renderer, map_missing, legacy, busy, unsupported, light_invalid, assumed,
                      surface_invalid, probe_invalid, empty_probe, override_kept, verify, converted,
                      approximate, skipped, blocked})
        if (text == hint) return true;
    return row.look && text == look_policy(row.profile, *row.look).fallback;
}

DiagnosticRow evaluate(const Offer &offer, LookProfile profile, bool available,
                       const DiagnosticRequest &r)
{
    DiagnosticRow row;
    row.profile = profile;
    row.feature = r.feature;
    row.object = r.object;
    row.look = r.look;
    auto &tips = row.remedies;
    if (!available || profile == LookProfile::Unknown || unsigned(profile) >= std::size(profiles))
        tips.emplace_back(renderer);
    if (r.missing_map) tips.emplace_back(map_missing);
    if (!check(offer, r.feature, r.version).supported)
        tips.emplace_back(!offer.extended ? legacy : !offer.ready ? busy : unsupported);
    if (r.light && validate_light(*r.light)) tips.emplace_back(light_invalid);
    if (r.surface && !valid_surface(*r.surface)) tips.emplace_back(surface_invalid);
    if (r.probe && validate_probe(*r.probe)) tips.emplace_back(probe_invalid);

    // Collect every independent remedy before resolving severity.
    const bool failed = !tips.empty() || r.observed == Compatibility::Blocked ||
                        unsigned(r.observed) > unsigned(Compatibility::Untested);
    if (r.local_override) tips.emplace_back(override_kept);
    if (r.probe && r.probe->samples == ProbeSamples::None) tips.emplace_back(empty_probe);
    if (r.look) {
        const auto policy = look_policy(profile, *r.look);
        if (policy.route == LookRoute::Unsupported) tips.emplace_back(policy.fallback);
    }
    if (failed) {
        row.status = Compatibility::Blocked;
        if (tips.empty()) tips.emplace_back(blocked);
    } else if (!tips.empty() || r.observed == Compatibility::Skipped) {
        row.status = Compatibility::Skipped;
        if (tips.empty()) tips.emplace_back(skipped);
    } else if (r.observed == Compatibility::Untested) {
        tips.emplace_back(verify);
    } else if (r.light && r.light->unit == LightUnit::Unknown) {
        row.status = Compatibility::Approximated;
        tips.emplace_back(assumed);
    } else {
        row.status = r.observed;
        if (row.status == Compatibility::Converted) tips.emplace_back(converted);
        if (row.status == Compatibility::Approximated) tips.emplace_back(approximate);
    }
    return row;
}

} // namespace

const char *compatibility_name(Compatibility status)
{
    constexpr const char *names[] = {"Exact", "Converted", "Approximated", "Skipped", "Blocked", "Untested"};
    return unsigned(status) < std::size(names) ? names[unsigned(status)] : "Blocked";
}

std::vector<DiagnosticRow> diagnose(const Offer &offer, LookProfile profile, bool available,
                                    const std::vector<DiagnosticRequest> &requests)
{
    std::vector<DiagnosticRow> rows;
    rows.reserve(requests.size());
    for (const auto &r : requests) rows.push_back(evaluate(offer, profile, available, r));
    return rows;
}

std::string diagnostic_summary(const DiagnosticRow &row)
{
    const auto index = unsigned(row.profile);
    std::string line = profiles[index < std::size(profiles) ? index : 0];
    line += " | ";
    line += feature_label(row.feature);
    if (row.look && unsigned(*row.look) < std::size(effects)) {
        line += " | ";
        line += effects[unsigned(*row.look)];
    }
    return line + " | " + compatibility_name(row.status);
}

std::string export_diagnostics(const std::vector<DiagnosticRow> &rows)
{
    std::string report = "Live Link compatibility v1\n";
    std::size_t number = 0;
    for (const auto &row : rows) {
        report += std::to_string(++number) + ". " + diagnostic_summary(row) + "\n";
        for (const auto &tip : row.remedies)
            if (shareable(tip, row)) report += "  - " + tip + "\n";
    }
    return report;
}

} // namespace bl::ll125
