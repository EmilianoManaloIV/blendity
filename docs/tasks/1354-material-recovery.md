# 1354: Missing material recovery

- **Status:** in review
- **Authorization:** Hub integration assignment for 1.2.6, CI #556 on 3a89f6bd7.
- **Requirements:** R-04, C-04, task 0996
- **Decisions:** none needed
- **Implementation:** assigned integration worker asset1354
- **PR:** #556 via Hub

## Goal
Verify that Refresh and save reconstruct a missing material while protecting a deliberate edit when another file returns. Four hosted logs report the first file comparison failing at line 92.

## Scope
Correct the recovery fixture for native Live Link identity persistence. Preserve the external replacement fixture, production save behavior and all unrelated wiring.

## Likely files
- tests/asset_recovery_0996.h, missing material case

## Acceptance criteria
1. Compare the complete reconstructed First.mat bytes against the original material including its persisted identity.
2. Keep the edited Second roughness at 0.125 and the returned file byte-for-byte unchanged.
3. Keep the two expected payloads distinct and retain the existing malformed and repaired file cases.

## Tests and checks to run
Check serialization and recovery paths, compile the affected test translation unit and check the diff and fragment. Hub runs BLENDITY_TEST_FILTER="0996 missing material recovery" and joined CI. No geometry stress applies.

## Risks and edge cases
Capturing expectations after Refresh could hide mutation. Reusing an identity in the external file could introduce a duplicate claim.

## Documentation to update
changelog.d/1354-material-recovery.md only. Test correction with no user-facing change.

## Outcome
The native writer includes live_link_id126 while the original expectation omitted it (scene_io.cpp lines 1725 and 2330). The test now checks both distinct payloads and reads the saved ID back. Independent MSVC syntax verification and changelog validation passed. A focused Windows probe passed native serialization, exclusive creation and ID reload with unrelated symbols unresolved in the isolated link. Hub retains the joined editor test and CI rerun.
