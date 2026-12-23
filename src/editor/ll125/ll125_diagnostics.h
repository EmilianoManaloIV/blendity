// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../scene/ll125/ll125_look.h"
#include "../../scene/ll125/ll125_protocol.h"

#include <optional>
#include <string>
#include <vector>

namespace bl::ll125 {

struct LightSpec;
struct ProbeSpec;
struct Surface;

enum class Compatibility { Exact, Converted, Approximated, Skipped, Blocked, Untested };
const char *compatibility_name(Compatibility status);

struct DiagnosticRequest {
    std::string feature, object; // Negotiated capability and local scene identity key.
    int version = 1;
    // Supply a verified outcome for this session, revision and profile only.
    Compatibility observed = Compatibility::Untested;
    bool missing_map = false, local_override = false;
    // Borrowed for diagnose() only. A probe request concerns baked samples.
    const LightSpec *light = nullptr;
    const ProbeSpec *probe = nullptr;
    const Surface *surface = nullptr;
    std::optional<LookFeature> look;
};

struct DiagnosticRow {
    LookProfile profile = LookProfile::Unknown;
    std::string feature, object;
    Compatibility status = Compatibility::Untested;
    std::vector<std::string> remedies;
    std::optional<LookFeature> look;
    bool green() const { return status == Compatibility::Exact; }
};

// Build once on evidence changes. Discard on scene change or reconnect.
std::vector<DiagnosticRow> diagnose(const Offer &offer, LookProfile profile,
                                    bool renderer_available,
                                    const std::vector<DiagnosticRequest> &requests);
std::string diagnostic_summary(const DiagnosticRow &row);
std::string export_diagnostics(const std::vector<DiagnosticRow> &rows);

} // namespace bl::ll125
