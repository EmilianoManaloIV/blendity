# 1281: Preserve Unity bulk slots on unchanged revisions

- **Status:** in review
- **Authorization:** Approved 1.2.6 Unity compatibility work, Hub assignment 1281
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** Skip renderer writes for an exact repeat of a validated assignment.
- **Implementation:** Hub Unity replay worker
- **PR:** Pending

## Goal

Accept a newer revision with identical resources without touching a Unity material. Preserve local slots and edits on changed assignments.

## Scope

Limit changes to Editor/LiveLinkBulk.cs and Tests/Editor/BulkTests.cs under bridges/unity/com.blendity.livelink.

## Acceptance criteria

Hub review requires a successful replacement before any edits in each pipeline. If a dirty counter drifts on an untouched material, verify actual serialized content before replacement. Replaying identical bindings keeps their native references and does not reset ownership stamps. Local replacement, shader mismatch, changed geometry and edits before a different material assignment remain protected.

## Tests and checks to run

Extend the native bulk test with an in-place edit followed by a changed assignment. Run Built-in and active URP EditMode replays under the Hub resource grant. Check fragment and diff.

## Risks and edge cases

A newer revision can repeat the exact resource IDs. Validate placement, mesh and live slots before treating the transfer as unchanged. Check the original material state for every actual write.

## Documentation to update

changelog.d/1281-unity-slot-replay.md

## Outcome

URP initially rejected an unchanged revision at BulkTests.cs line 324. Review added a successful material ID change before any edits. In 1281a the dirty count rejected that replacement in URP while Built-in accepted it. The serialized snapshot then exposed a redundant Standard opaque override being removed during validation in 1281e. New opaque Standard bulk materials use the native tag. Material snapshots use weak keys and include texture references because editor JSON may omit transient textures.

Unity 2022.3.22f1 EditMode results in D:/blab/p126/unity126a/trials/1281f_u376b.xml and 1281f_u376u.xml each had 42 passes, zero failures and two skips. Both passed the original bulk regression, untouched material replacement across both slots, in-place property preservation and local texture protection. Captured environment and GPU lightmap tests skipped. No rendered claim.
