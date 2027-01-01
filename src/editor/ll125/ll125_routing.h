// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../image/export_preferences.h"
#include <cstdint>
#include <functional>
#include <string>
#include <utility>

namespace bl::ll125 {

enum class BakeMode { Automatic, Blendity, Destination, Lights };
enum class BakeRoute { Keep, Lights, Import, Source, Destination };

// Per target. Capabilities come from the current ready session and renderer.
// current requires decoded, complete pages and matching mesh, placement and GI revisions.
struct BakeRequest {
    BakeMode mode = BakeMode::Automatic;
    bool ready = false, protected_bake = false, replace_confirmed = false;
    bool static_gi = false, uv2 = false, durable = false;
    bool atlas = false, current = false, shader = false, composition = false;
    bool direction = false, mask = false, origin_echo = false;
    bool native = false, source = false;
    uint32_t width = 0, height = 0, flags = 0; // Existing or proposed BAP1 page.
    export_preferences::Fields lightmap;
    uint64_t source_ms = 0, native_ms = 0; // Worker estimates. Zero means unknown.
};

struct BakePlan {
    BakeRoute route;
    std::string reason;
    uint64_t estimate_ms;
    bool suppress_direct; // Only matching lights after successful import.
};

BakePlan plan_bake(const BakeRequest &request);

enum class BakePhase { Idle, Running, Validating, Staged, Complete, Cancelled, TimedOut,
                       Disconnected, Obsolete, Failed };
enum class BakeStart { NoneRequested, Manual, Debounced };
struct BakeApproval {
    BakeStart start = BakeStart::NoneRequested;
    bool project_opt_in = false;
    bool dirty_timer_fired = false; // One-shot 1078 RebakeTimer for this edit.
};

struct BakeResult {
    uint64_t asset = 0;
    bool stale = false;
    bool visible = false;
};

// One controller per project/peer/owner. Serialize on the editor thread.
// Pass fresh, increasing worker IDs across reconnects. Stop the worker and
// discard its staging copy on interruption. Only commit may swap the asset.
class BakeJob {
public:
    explicit BakeJob(BakeResult previous = {}) : result_(previous) {}
    bool start(uint64_t id, const BakeRequest &request, BakeApproval approval);
    bool progress(uint64_t id, unsigned percent);
    bool validate(uint64_t id, uint64_t staged_asset);
    // swap must be an atomic, non-reentrant editor-thread operation.
    bool commit(uint64_t id, const std::function<bool(uint64_t)> &swap);
    bool stop(uint64_t id, BakePhase cause);
    void invalidate(bool still_displayable);
    bool active() const;
    BakePhase phase() const { return phase_; }
    unsigned percent() const { return percent_; }
    BakeResult result() const { return result_; }
    uint64_t id() const { return id_; }

private:
    // Inspector copies retain status, never permission to mutate a worker.
    // Moving a controller transfers that permission exactly once.
    struct Authority {
        bool owner = true;
        Authority() = default;
        Authority(const Authority &) : owner(false) {}
        Authority &operator=(const Authority &other)
        {
            if (this != &other) owner = false;
            return *this;
        }
        Authority(Authority &&other) noexcept : owner(std::exchange(other.owner, false)) {}
        Authority &operator=(Authority &&other) noexcept
        {
            if (this != &other) owner = std::exchange(other.owner, false);
            return *this;
        }
    } authority_;
    BakePhase phase_ = BakePhase::Idle;
    BakeResult result_;
    uint64_t id_ = 0, staged_ = 0;
    unsigned percent_ = 0;
};

} // namespace bl::ll125
