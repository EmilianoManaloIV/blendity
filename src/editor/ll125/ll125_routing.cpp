// SPDX-License-Identifier: GPL-2.0-or-later
#include "ll125_routing.h"

namespace bl::ll125 {
namespace {

const char *atlas_issue(const BakeRequest &r)
{
    if (r.origin_echo) return "Cannot return imported lighting to its origin.";
    if (!r.atlas) return "Receiver lacks atlas support.";
    if (!r.shader) return "Use a compatible lightmap shader.";
    if (!r.composition) return "Resolve direct and indirect light composition first.";
    if (r.flags & ~7u) return "Unknown atlas channels.";
    if ((r.flags & 1) && !r.direction) return "Receiver lacks directional pages.";
    if ((r.flags & 2) && !r.mask) return "Receiver lacks shadow masks.";
    if (!r.width || !r.height || r.width > 2048 || r.height > 2048)
        return "Choose page dimensions from 1 to 2048.";
    return nullptr;
}

BakePlan destination(const BakeRequest &r, std::string reason)
{
    if (!r.native)
        return {BakeRoute::Lights, reason + "Native baking unavailable. Keep lights live.", 0, false};
    if (!r.durable)
        return {BakeRoute::Lights, reason + "Save a durable local copy first. Keep lights live.", 0, false};
    return {BakeRoute::Destination, reason + "Stage a native bake on a local copy.", r.native_ms, false};
}

} // namespace

BakePlan plan_bake(const BakeRequest &r)
{
    if (!r.ready)
        return {BakeRoute::Keep, "No ready session. Preserve existing lighting and legacy handling.", 0, false};
    if (r.mode == BakeMode::Lights)
        return {BakeRoute::Lights, "Keep lights live and leave baked assets untouched.", 0, false};
    if (r.protected_bake && (!r.replace_confirmed || r.mode == BakeMode::Automatic))
        return {BakeRoute::Keep, "Select an explicit route and confirm replacement of local lighting.", 0, false};
    if (!r.static_gi)
        return {BakeRoute::Lights, "Only static GI contributors qualify. Keep lights live.", 0, false};
    if (!r.uv2)
        return {BakeRoute::Lights, "Generate UV2 on a copy first. Keep lights live.", 0, false};
    if (r.mode == BakeMode::Destination) return destination(r, {});
    if (r.mode != BakeMode::Automatic && r.mode != BakeMode::Blendity)
        return {BakeRoute::Keep, "Unknown route. Select a lighting mode.", 0, false};

    const char *issue = atlas_issue(r);
    if (!issue && r.current)
        return {BakeRoute::Import, "Reuse the verified Blendity atlas.", 0, (r.flags & 4) != 0};
    if (r.mode == BakeMode::Automatic)
        return destination(r, std::string(issue ? issue : "Atlas missing or stale.") + " ");
    if (issue)
        return {BakeRoute::Lights, std::string(issue) + " Keep lights live.", 0, false};
    if (!r.source)
        return {BakeRoute::Lights, "Atlas missing or stale. Enable source baking or keep lights live.", 0, false};
    return {BakeRoute::Source, "Bake a new Blendity atlas, then recheck before import.", r.source_ms, false};
}

bool BakeJob::active() const
{
    return phase_ == BakePhase::Running || phase_ == BakePhase::Validating || phase_ == BakePhase::Staged;
}

bool BakeJob::start(uint64_t id, const BakeRequest &r, BakeApproval approval)
{
    if (!authority_.owner || active() || id <= id_) return false;
    const auto route = plan_bake(r).route;
    if (route != BakeRoute::Source && route != BakeRoute::Destination) return false;
    if (approval.start != BakeStart::Manual &&
        (approval.start != BakeStart::Debounced || route != BakeRoute::Destination ||
         r.protected_bake || !approval.project_opt_in || !approval.dirty_timer_fired))
        return false;
    id_ = id;
    percent_ = 0;
    phase_ = BakePhase::Running;
    return true;
}

bool BakeJob::progress(uint64_t id, unsigned percent)
{
    if (!authority_.owner || id != id_ || phase_ != BakePhase::Running || percent < percent_ || percent > 100) return false;
    percent_ = percent;
    if (percent == 100) phase_ = BakePhase::Validating;
    return true;
}

bool BakeJob::validate(uint64_t id, uint64_t staged_asset)
{
    if (!authority_.owner || id != id_ || phase_ != BakePhase::Validating) return false;
    if (!staged_asset || staged_asset == result_.asset) {
        stop(id, BakePhase::Failed);
        return false;
    }
    staged_ = staged_asset;
    phase_ = BakePhase::Staged;
    return true;
}

bool BakeJob::commit(uint64_t id, const std::function<bool(uint64_t)> &swap)
{
    if (!authority_.owner || id != id_ || phase_ != BakePhase::Staged) return false;
    if (!swap || !swap(staged_)) {
        stop(id, BakePhase::Failed);
        return false;
    }
    result_ = {staged_, false, true};
    staged_ = 0;
    phase_ = BakePhase::Complete;
    return true;
}

bool BakeJob::stop(uint64_t id, BakePhase cause)
{
    if (!authority_.owner || id != id_ || !active()) return false;
    if (cause != BakePhase::Cancelled && cause != BakePhase::TimedOut &&
        cause != BakePhase::Disconnected && cause != BakePhase::Obsolete && cause != BakePhase::Failed)
        return false;
    staged_ = 0;
    phase_ = cause;
    return true;
}

void BakeJob::invalidate(bool still_displayable)
{
    if (!authority_.owner) return;
    stop(id_, BakePhase::Obsolete);
    if (!result_.asset) return;
    result_.stale = true;
    result_.visible = result_.visible && still_displayable;
}

} // namespace bl::ll125
