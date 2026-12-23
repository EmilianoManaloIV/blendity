// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace bl::ll125 {

enum class EditAuthority { Locked, Review, Trusted };
enum class EditDecision { Stage, Approve, Reject };
enum class EditStatus { Invalid, Disabled, Forbidden, Conflict, Review, Rejected, Replay, Unchanged, Applied };

struct EditField {
    std::uint64_t revision = 0;
    std::string value;
    EditAuthority authority = EditAuthority::Locked;
    bool local_override = false;
};

// Built locally for one negotiated peer. Only include live, validated managed bindings.
struct EditContext {
    bool enabled = false;
    std::string project, origin;
    std::uint64_t revision = 0, last_sequence = 0;
    std::map<std::pair<std::string, std::string>, EditField> fields;
};

struct EditChange {
    std::string target, field;
    std::uint64_t base = 0;
    std::string value;
};

struct EditProposal {
    int version = 1;
    std::string project, origin;
    std::uint64_t sequence = 0;
    std::vector<EditChange> changes;
};

struct EditWrite {
    std::string target, field, before, after;
};

struct EditResult {
    EditStatus status = EditStatus::Invalid;
    std::uint64_t revision = 0;
    std::vector<EditWrite> writes;
};

struct EditAck {
    int version = 1;
    std::string project, origin;
    std::uint64_t sequence = 0;
    EditStatus status = EditStatus::Invalid;
    std::uint64_t revision = 0;
};

// Approve only the exact reviewed proposal. Commit Applied as one transaction before ack.
EditResult evaluate_edit(const EditContext &context, const EditProposal &proposal,
                         EditDecision decision = EditDecision::Stage);
const char *edit_status_name(EditStatus status);
bool edit_should_forward(const EditProposal &proposal, const std::string &peer);
// Delivery bookkeeping only. Repeated acknowledgements cannot create writes.
bool edit_ack_matches(const EditProposal &proposal, const EditAck &ack);

} // namespace bl::ll125
