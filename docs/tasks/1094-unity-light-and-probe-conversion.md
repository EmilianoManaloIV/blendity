# 1094: Unity light and probe conversion

- **Status:** in review
- **Authorization:** owner-approved 1.2.5 plan, 1094
- **Requirements:** R-05 lighting, R-06 interchange, R-11 GI, Q-03 through Q-06 tests, bounded work and recovery. R-10 camera filters unchanged.
- **Decisions:** ADR 0116, 0183, 0197
- **Implementation:** Unity receiver worker
- **PR:** Hub integration

## Goal
Translate tagged lighting and preserve local probe data while previewing imported SH.

## Scope
- In scope are light units, shadows, area bake warnings, reflection settings and explicit capture, validated Unity SH preview and restore.
- Outside scope are wire negotiation, source sampling, bake scheduling and pipeline parity.

## Likely files
Unity Editor Photometry.cs, LiveLinkWorld.cs and LiveLinkLightVolumes.cs, tools/ll125/tests/1094.

## Acceptance criteria
1. A 100 cd spot yields a 25 lux axial reference at 2 m. Invalid combinations leave destination unchanged. Legacy intensity remains compatible.
2. Area fixtures report bake needs. Reflection configuration alone never counts as a capture.
3. Distinct SH cells vary along a moving path. Rejected replacements preserve the last result and cleanup restores prior probes without overwriting local edits.

## Tests and checks to run
Isolated CPU checks and Unity sandbox fixture via Hub. Joined Character studio, Night city, Festival, reconnect, reopen, cancellation and profile checks per checks.md. Hub owns full regression and stress.

## Risks and edge cases
Unity probe topology belongs to the destination. Require matching positions and explicit consent for preview. Keep capture separate from import and avoid per-frame scans.

## Documentation to update
changelog.d/1094-unity-light-and-probe-conversion.md

## Outcome
Implemented using 1091 partial dispatch and 1071 v4 lighting records. Independent testing found a preview replacement issue and review identified primary retirement and reconnect ownership gaps. Added guards and regression fixtures. CPU photometry and Roslyn API diagnostics passed. Hub owns joined editor checks including moving receiver, reflection capture and offline restoration. Current sender delivers placement only. SH payload handling needs a fixture or future capture transport.
