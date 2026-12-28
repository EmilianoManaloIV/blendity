# 1345: Verify relayed Blender live observations

- **Status:** in review
- **Authorization:** Hub dispatch for owner-approved 1.2.5 #555, audit7fed issue 5
- **Requirements:** R-05, R-06, Q-03, Q-05
- **Decisions:** ADR 0055, ADR 0216
- **Implementation:** assigned relay1345 worker on 7feddffca
- **PR:** [#555](https://github.com/EmilianoManaloIV/blendity/pull/555)

## Goal
Bind visual observations to independent relay bytes and actual Blender renderer observations even when the disconnect arrives after the relay cut.

## Scope
Offline collector only. Preserve direct receiver checks for other apps and keep replay and diagnostics separate. No native runs, changes to captures, or visual credit.

## Likely files
tools/ll125/visual/collect.py and test_relay_binding.py.

## Acceptance criteria
1. Thread --wire through collection with --live. Require wire for live Blender. Always call live/verify.py check_wire when supplied. Never retry as direct. Preserve source, receiver, disconnect, recovery and stage windows.
2. Match sender, binding, stage, integer sequence, session and actual connection peer including after recovery. For Blender require the logged profile and digest-bound original run readbacks to agree with the observed engine before translating BLENDER_EEVEE or CYCLES to the scheduled profile.
3. Bind all ten q786 scenes at their actual revision. Reject missing, stale, corrupt or unrelated wire, wrong renderer or peer, invalid times, replay and mismatched observations. Preserve diagnostic and comparison gates.

## Tests and checks to run
Focused Python unit discovery, real archived positives and scratch mutations, fresh independent testing then review, fragment and diff checks. Hub owns joined runs.

## Risks and edge cases
The normalized peer belongs to the first session. The recovered peer must come from the second wire connection. The live readbacks establish renderer identity only for the sampled stages.

## Documentation to update
changelog.d/1345-relay-binding.md and collector CLI help.

## Outcome
On the original q786 revision 786c8b7e3a13bb7a2ea5df3e5da140aa1abe83a2,
live/verify.py receiver in direct mode rejected all ten Blender disconnects.
With the matching wire directory, collect.bind_live verified 40 Blender stage
observations across those scenes. Nineteen mutations of scratch copies failed,
including a replaced recovery peer with recomputed readback digests.
The unchanged Mansion binding then passed again. See the Hub handoff for
reproduction. This verifies evidence binding only.

Independent review found missing sync and frame-count checks. The collector now
requires the sync and binding frames before each observation and checks the
native message count against the wire length. Independent retest passed ten
focused cases and re-review approved. Python discovery under
tools/ll125/visual passed all 39 tests, including rejection of non-integer
native disconnect times and missing images. Hub still needs fresh joined
evidence and separate visual qualification.
