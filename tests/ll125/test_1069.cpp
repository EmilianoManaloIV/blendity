// SPDX-License-Identifier: GPL-2.0-or-later
#include <limits>
#include "../test_common.h"
#include "../../src/scene/ll125/ll125_edits.h"

namespace {
using namespace bl::ll125;

const std::string wall = "v1/house/room/i1/wall";
const std::string original = "[0,0,0,0,0,0,1,1,1,1]";
const std::string moved = "[1,0,0,0,0,0,1,1,1,1]";

EditContext house()
{
    return {true, "house", "unity1", 7, 8,
            {{{wall, "transform"}, {7, original, EditAuthority::Trusted}},
             {{wall, "light"}, {7, "100", EditAuthority::Trusted}}}};
}

EditProposal move_wall()
{
    return {1, "house", "unity1", 9, {{wall, "transform", 7, moved}}};
}

void expect_no_writes(const EditContext &context, const EditProposal &proposal, EditStatus expected,
                      EditDecision decision = EditDecision::Stage)
{
    const auto result = evaluate_edit(context, proposal, decision);
    CHECK(result.status == expected);
    CHECK(result.revision == context.revision);
    CHECK(result.writes.empty());
}
} // namespace

void run_ll125_1069_tests()
{
    using namespace bl::ll125;

    test("Return edits require an invited peer and local permission for each managed field", [] {
        auto context = house();
        auto proposal = move_wall();
        CHECK(!EditContext{}.enabled);
        context.enabled = false;
        expect_no_writes(context, proposal, EditStatus::Disabled, EditDecision::Approve);
        context.enabled = true;
        proposal.project = "House";
        expect_no_writes(context, proposal, EditStatus::Forbidden);
        proposal = move_wall();
        proposal.origin = "Unity1";
        expect_no_writes(context, proposal, EditStatus::Forbidden);
        proposal = move_wall();
        proposal.changes.push_back({"wall", "light", 7, "200"});
        expect_no_writes(context, proposal, EditStatus::Forbidden);
        proposal.changes.back().target = wall;
        auto &light = context.fields.at({wall, "light"});
        light.authority = EditField{}.authority;
        expect_no_writes(context, proposal, EditStatus::Forbidden, EditDecision::Approve);
        light.authority = EditAuthority::Trusted;
        light.local_override = true;
        expect_no_writes(context, proposal, EditStatus::Forbidden, EditDecision::Approve);
        proposal.changes.back().field = "script";
        context.fields[{wall, "script"}] = {7, "old", EditAuthority::Trusted};
        expect_no_writes(context, proposal, EditStatus::Forbidden, EditDecision::Approve);
    });

    test("Mesh, collider and volume group changes need review even for trusted peers", [] {
        for (const char *field : {"mesh", "collider", "volume_group"}) {
            auto context = house();
            auto proposal = move_wall();
            context.fields[{wall, field}] = {5, "old", EditAuthority::Trusted};
            proposal.changes.push_back({wall, field, 5, "new"});
            expect_no_writes(context, proposal, EditStatus::Review);
            const auto approved = evaluate_edit(context, proposal, EditDecision::Approve);
            CHECK(approved.status == EditStatus::Applied);
            CHECK(approved.writes.size() == 2);
        }
    });

    test("Accepting a move conflicts with another move but leaves a light change eligible", [] {
        auto context = house();
        const auto result = evaluate_edit(context, move_wall());
        CHECK(result.status == EditStatus::Applied);
        CHECK(result.revision == 8);
        CHECK(result.writes.size() == 1);
        if (result.writes.size() != 1) return;
        auto &transform = context.fields.at({wall, "transform"});
        CHECK(transform.value == original && transform.revision == 7);
        context.revision = result.revision;
        transform = {result.revision, result.writes.front().after, EditAuthority::Trusted};

        context.origin = "blender2";
        EditProposal second{1, "house", "blender2", 9, {{wall, "light", 7, "200"}}};
        second.changes.push_back({wall, "transform", 7, original});
        expect_no_writes(context, second, EditStatus::Conflict);
        second.changes.pop_back();
        ++second.sequence;
        const auto independent = evaluate_edit(context, second);
        CHECK(independent.status == EditStatus::Applied);
        CHECK(independent.revision == 9);
        CHECK(independent.writes.size() == 1);
        if (!independent.writes.empty()) CHECK(independent.writes.front().field == "light");
    });

    test("Review can be cancelled and cannot overwrite an override or a later Undo", [] {
        auto context = house();
        auto proposal = move_wall();
        auto &transform = context.fields.at({wall, "transform"});
        transform.authority = EditAuthority::Review;
        expect_no_writes(context, proposal, EditStatus::Review);
        expect_no_writes(context, proposal, EditStatus::Rejected, EditDecision::Reject);
        ++proposal.sequence;
        expect_no_writes(context, proposal, EditStatus::Review);
        transform.local_override = true;
        expect_no_writes(context, proposal, EditStatus::Forbidden, EditDecision::Approve);
        transform.local_override = false;
        // An intervening edit and Undo restored the same bytes at a new stamp.
        context.revision = transform.revision = 9;
        expect_no_writes(context, proposal, EditStatus::Conflict, EditDecision::Approve);
        proposal.changes.front().value = original;
        expect_no_writes(context, proposal, EditStatus::Conflict);
    });

    test("One accepted batch records reversible differences and skips untouched values", [] {
        auto context = house();
        context.fields.at({wall, "light"}).authority = EditAuthority::Review;
        context.fields[{wall, "material"}] = {3, "oak", EditAuthority::Trusted};
        auto proposal = move_wall();
        proposal.changes.push_back({wall, "light", 7, "200"});
        proposal.changes.push_back({wall, "material", 3, "oak"});
        expect_no_writes(context, proposal, EditStatus::Review);
        const auto result = evaluate_edit(context, proposal, EditDecision::Approve);
        CHECK(result.status == EditStatus::Applied && result.revision == 8);
        CHECK(result.writes.size() == 2);
        for (const auto &write : result.writes) {
            CHECK(write.target == wall);
            CHECK((write.field == "transform" && write.before == original && write.after == moved) ||
                  (write.field == "light" && write.before == "100" && write.after == "200"));
            auto &field = context.fields.at({write.target, write.field});
            CHECK(field.value == write.before);
            field.value = write.after;
            field.revision = result.revision;
        }
        context.revision = result.revision;
        ++proposal.sequence;
        proposal.changes[0].base = proposal.changes[1].base = 8;
        expect_no_writes(context, proposal, EditStatus::Unchanged);
    });

    test("Reconnecting cannot repeat accepted edits or echo them to their sender", [] {
        const auto proposal = move_wall();
        auto context = house();
        context.last_sequence = proposal.sequence;
        expect_no_writes(context, proposal, EditStatus::Replay, EditDecision::Approve);
        ++context.last_sequence;
        expect_no_writes(context, proposal, EditStatus::Replay);
        CHECK(!edit_should_forward(proposal, "unity1"));
        CHECK(edit_should_forward(proposal, "blender2"));
        CHECK(!edit_should_forward(proposal, ""));
        EditAck ack{1, "house", "unity1", 9, EditStatus::Applied, 8};
        CHECK(std::string(edit_status_name(ack.status)) == "applied");
        CHECK(edit_ack_matches(proposal, ack));
        CHECK(edit_ack_matches(proposal, ack));
        auto other = ack;
        ++other.version;
        CHECK(!edit_ack_matches(proposal, other));
        other = ack;
        other.project = "House";
        CHECK(!edit_ack_matches(proposal, other));
        other = ack;
        other.origin = "unity2";
        CHECK(!edit_ack_matches(proposal, other));
        other = ack;
        ++other.sequence;
        CHECK(!edit_ack_matches(proposal, other));
        other = ack;
        other.revision = 0;
        CHECK(!edit_ack_matches(proposal, other));
        other = ack;
        other.status = static_cast<EditStatus>(99);
        CHECK(!edit_ack_matches(proposal, other));
    });

    test("Malformed proposals and duplicate fields leave the entire batch untouched", [] {
        auto context = house();
        auto proposal = move_wall();
        proposal.version = 2;
        expect_no_writes(context, proposal, EditStatus::Invalid);
        proposal.version = 1;
        proposal.sequence = 0;
        expect_no_writes(context, proposal, EditStatus::Invalid);
        proposal = move_wall();
        proposal.changes.clear();
        expect_no_writes(context, proposal, EditStatus::Invalid);
        proposal = move_wall();
        proposal.changes.push_back({wall, "transform", 7, original});
        expect_no_writes(context, proposal, EditStatus::Invalid);
        proposal.changes.back() = {wall, "light", 0, "200"};
        expect_no_writes(context, proposal, EditStatus::Invalid);
        proposal.changes.back() = {wall, "light", 7, ""};
        expect_no_writes(context, proposal, EditStatus::Invalid);
        proposal.changes.back().value = std::string("2\0x", 3);
        expect_no_writes(context, proposal, EditStatus::Invalid);
        context.revision = (std::numeric_limits<std::uint64_t>::max)();
        expect_no_writes(context, move_wall(), EditStatus::Invalid);
    });

    test("Return edits respect the row and combined before and after size limits", [] {
        auto context = house();
        EditProposal proposal{1, "house", "unity1", 9, {}};
        for (int i = 0; i < 256; ++i) {
            const auto target = wall + std::to_string(i);
            context.fields[{target, "light"}] = {7, "1", EditAuthority::Trusted};
            proposal.changes.push_back({target, "light", 7, "2"});
        }
        proposal.changes.back().value.assign(1024 * 1024 - 511, '2');
        const auto exact = evaluate_edit(context, proposal);
        CHECK(exact.status == EditStatus::Applied && exact.writes.size() == 256);
        proposal.changes.back().value += '2';
        expect_no_writes(context, proposal, EditStatus::Invalid);
        proposal.changes.back().value = "2";
        proposal.changes.push_back({wall, "light", 7, "200"});
        expect_no_writes(context, proposal, EditStatus::Invalid);
    });
}
