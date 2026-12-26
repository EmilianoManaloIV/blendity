# 1320: Keep Unity atlas charts intact during supplemental mesh delivery

- **Status:** in review
- **Authorization:** Hub assignment for owner-approved Blendity 1.2.5 release correction
- **Requirements:** R-05, R-06, R-11
- **Decisions:** ADR 0183 and 0213
- **Implementation:** dual1320 Unity receiver worker on 727fe12ad
- **PR:** [#555](https://github.com/EmilianoManaloIV/blendity/pull/555)

## Goal
Let a page-only update reuse the exact UV2 chart even when a legacy lightmap GLB arrives for the same owner.

## Scope
Coordinate Unity legacy bindings and committed atlas state per owner. Preserve both protocols, the exact geometry signature and local overrides. Sender geometry, retries and live verification belong to other workers or Hub.

## Likely files
Unity Editor LiveLinkLightmaps.cs, LiveLinkBulk.cs and Tests/Editor/BulkTests.cs, plus standalone C# checks under tools/ll125/tests/1320.

## Acceptance criteria
1. Legacy bind, clear and delayed supplemental completion cannot overwrite a committed chart or transiently detach its page before atlas validation.
2. A page-only delta can reuse the exact chart. A one-bit local UV edit still fails the signature check. Local material and renderer edits survive supplemental delivery.
3. Preserve initial legacy delivery, unrelated owners, reset and fresh delivery after atlas clear. Expire superseded binding tokens.

## Tests and checks to run
Run focused offline C# checks, independent testing and review, fragment and whitespace checks. Hub repeats r5 and r8, override, clear, restart and joined gates.

## Risks and edge cases
The double V flip loses float bits. Late workers can finish after an atlas commit. A rejected atlas must retain prior ownership.

## Documentation to update
changelog.d/1320-unity-atlas-ownership.md with README section.

## Outcome
The receiver retires pending legacy tokens on successful atlas installation and protects each committed owner through atlas clear or reset. The exact signature is unchanged.

PowerShell 7 tools/ll125/tests/1320/check.ps1 passed nine checks. The independent tester repeated them and passed three more for token replacement, untouched owners and selective clear. Restoring each original receiver file separately failed the expected regression. Offline API diagnostics passed against Unity 2022.3.22f1 and 6000.6.7f1 with the matching version symbols. The 1095 script needed UNITY_6000_5_OR_NEWER supplied in memory for 6.6. Hub still owns the Unity EditMode replay, live dual delivery, restart, joined checks and CI.

Independent review approved the receiver and tests. Recorded check results and added the requested usability row. No blocking findings.
