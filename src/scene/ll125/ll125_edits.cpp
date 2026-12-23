// SPDX-License-Identifier: GPL-2.0-or-later
#include "ll125_edits.h"

#include <limits>
#include <set>

namespace bl::ll125 {

const char *edit_status_name(EditStatus status)
{
    switch (status) {
        case EditStatus::Invalid: return "invalid";
        case EditStatus::Disabled: return "disabled";
        case EditStatus::Forbidden: return "forbidden";
        case EditStatus::Conflict: return "conflict";
        case EditStatus::Review: return "review";
        case EditStatus::Rejected: return "rejected";
        case EditStatus::Replay: return "replay";
        case EditStatus::Unchanged: return "unchanged";
        case EditStatus::Applied: return "applied";
    }
    return "invalid";
}

static bool valid_peer(const std::string &peer)
{
    return !peer.empty() && peer.size() <= 64 &&
           peer.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._:-") ==
               std::string::npos;
}

static bool valid_envelope(const EditProposal &p)
{
    return p.version == 1 && p.sequence && valid_peer(p.origin) && !p.project.empty() &&
           p.project.size() <= 128 && p.project.find('\0') == std::string::npos;
}

bool edit_should_forward(const EditProposal &p, const std::string &peer)
{
    return valid_envelope(p) && valid_peer(peer) && peer != p.origin;
}

bool edit_ack_matches(const EditProposal &p, const EditAck &ack)
{
    return valid_envelope(p) && ack.version == p.version && ack.project == p.project &&
           ack.origin == p.origin && ack.sequence == p.sequence && ack.revision &&
           ack.status >= EditStatus::Invalid && ack.status <= EditStatus::Applied;
}

static bool can_apply_directly(const std::string &field)
{
    return field == "transform" || field == "hierarchy" || field == "camera" ||
           field == "light" || field == "material";
}

EditResult evaluate_edit(const EditContext &context, const EditProposal &p, EditDecision decision)
{
    const auto stop = [&](EditStatus status) { return EditResult{status, context.revision, {}}; };
    if (!context.enabled) return stop(EditStatus::Disabled);
    if (!valid_envelope(p) || !context.revision || p.changes.empty() || p.changes.size() > 256)
        return stop(EditStatus::Invalid);
    if (context.project != p.project || context.origin != p.origin) return stop(EditStatus::Forbidden);
    if (p.sequence <= context.last_sequence) return stop(EditStatus::Replay);
    if (decision == EditDecision::Reject) return stop(EditStatus::Rejected);
    if (decision != EditDecision::Stage && decision != EditDecision::Approve)
        return stop(EditStatus::Invalid);

    std::set<std::pair<std::string, std::string>> seen;
    std::size_t remaining = 1024 * 1024;
    bool review = false;
    EditResult result;
    for (const auto &change : p.changes) {
        const auto &field = change.field;
        if (!change.base || change.target.empty() || change.target.size() > 518 ||
            change.target.find('\0') != std::string::npos || field.size() > 32 ||
            change.value.empty() || change.value.size() > remaining ||
            change.value.find('\0') != std::string::npos)
            return stop(EditStatus::Invalid);
        remaining -= change.value.size();
        const bool direct = can_apply_directly(field);
        if (!direct && field != "mesh" && field != "collider" && field != "volume_group")
            return stop(EditStatus::Forbidden);
        const auto entry = seen.emplace(change.target, field);
        if (!entry.second) return stop(EditStatus::Invalid);
        const auto it = context.fields.find(*entry.first);
        if (it == context.fields.end()) return stop(EditStatus::Forbidden);
        const auto &current = it->second;
        if (current.local_override || (current.authority != EditAuthority::Trusted &&
                                       current.authority != EditAuthority::Review))
            return stop(EditStatus::Forbidden);
        if (!current.revision || current.revision > context.revision || current.value.size() > remaining)
            return stop(EditStatus::Invalid);
        remaining -= current.value.size();
        // Test even unchanged rows so a stale batch cannot silently pass after an undo.
        if (current.revision != change.base) return stop(EditStatus::Conflict);
        if (current.value == change.value) continue;
        review = review || !direct || current.authority == EditAuthority::Review;
        result.writes.push_back({change.target, field, current.value, change.value});
    }
    if (result.writes.empty()) return stop(EditStatus::Unchanged);
    if (context.revision == (std::numeric_limits<std::uint64_t>::max)()) return stop(EditStatus::Invalid);
    if (review && decision == EditDecision::Stage) return stop(EditStatus::Review);
    result.status = EditStatus::Applied;
    result.revision = context.revision + 1;
    return result;
}

} // namespace bl::ll125
