# 1349: Isolate volume probe identities and Unreal callbacks

- **Status:** in review
- **Authorization:** Owner-approved 1.2.5 Hub dispatch for #555, round 1349.
- **Requirements:** R-06, R-11 and Q-03 through Q-06 under ADR 0212.
- **Decisions:** ADR 0212 applies. No protocol or ownership changes.
- **Implementation:** Assigned worker across sender staging and Unreal probe.
- **PR:** [#555](https://github.com/EmilianoManaloIV/blendity/pull/555) via Hub.

## Goal
Allow the disposable volume sender to identify its saved scene for Unreal and finish
a nested editor callback without aborting a live observation.

## Scope
- In scope are scratch project preparation and Unreal tick dispatch.
- Exclude native write policy, source projects, traversal changes and release acceptance.

## Likely files
- tools/ll125/volumes/sandbox.py and probes/live.py under the same directory.
- tests/test_volume_scope1349.py for independent CPU regressions.

## Acceptance criteria
1. Before sender startup, scope its project to the fresh case under the scratch base.
   Create distinct 32 lowercase hex byte identities in source.scene.ll125/identity
   and, only for a copied input, input.scene.ll125/identity. Keep input bytes,
   receiver environments and parent settings intact. Independent cases get fresh IDs.
2. Reject outside paths, linked inputs and spent cases including existing markers
   before launching or overwriting. Preserve revision and process checks.
3. A nested Unreal tick during generator execution does nothing. Later ticks resume,
   normal completion unregisters and releases the script, and real failure or timeout
   still records unreal.failure and tears down.

## Tests and checks to run
Use temporary cases with mocked launches and a simulated Unreal callback. Run the
existing launcher check and fragment audit. Hub owns native joined checks and CI.
No geometry or stress changes.

## Risks and edge cases
Generated fixtures lack input.scene. An inventory probe can use a separate scratch
subdirectory. Never adopt a previous marker or change CanWrite.

## Documentation to update
Add changelog.d/1349-volume-scope.md. This affects test tools only.

## Outcome
Independent CPU tests (py -3 -B tests/test_volume_scope1349.py -v) passed
nine checks. Windows denied symbolic link creation (1314), so that check
skipped. Hard-link rejection passed. A separate Windows junction to an outside
case was refused before writes. Both sender scope and nested save regressions
failed on the base revision 52a191a9a and passed here.
The manifest and synthetic capture tests and all five test_sandbox.py checks
passed using a fresh stage and the e5edc13d-b archive. All 196 fragments
validated. The Hub retains joined review, native runs, walks and CI.
