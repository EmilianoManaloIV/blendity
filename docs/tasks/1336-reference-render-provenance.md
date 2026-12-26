# 1336: Reference render provenance

- **Status:** in review
- **Authorization:** Hub #555 release blocker on a300a64b2
- **Requirements:** R-05, R-10, Q-03, Q-04 and Q-06. Diagnostic only, no project edits.
- **Decisions:** ADR 0216, ADR 0134
- **Implementation:** source1336
- **PR:** [#555](https://github.com/EmilianoManaloIV/blendity/pull/555) via Hub

## Goal
Bind independently observed Blendity camera and sampling controls to saved 1132 reference images.

## Scope
Opt-in headless CPU reference diagnostics only. Preserve pixels and defaults. No collector, Unity, render feature or qualification change.

## Likely files
src/editor/editor.h, src/editor/render_view.cpp, focused tests under tests/ and changelog.d/1336-reference-render-provenance.md.

## Acceptance criteria
1. Only a fresh explicit diagnostic run ID enables receipts for completed headless camera renders. Reject preview, incomplete and failed saves.
2. Preserve snapshot camera matrices, projection, render dimensions, local playback time, display settings, ordered filters and completed sampling across later edits. Distinguish CPU pixel sampling from bake seed and local time from shared frame.
3. Bind each explicit PNG or EXR save to its actual bytes and job. No paths or claims of unobserved controls. Detect changed bytes or stale receipts by independent digest and run checks.

## Tests and checks to run
Focused CPU fixtures and negative cases, fragment and whitespace checks. Hub runs native editor and renderer groups, joined checks and scratch paired capture.

## Risks and edge cases
Fallback formats, progressive and superseded jobs, filtered images without linear output and missing shared clocks cannot establish parity.

## Documentation to update
Matching changelog fragment and Hub sample contract.

## Outcome
The headless runner supplies a fresh 32-character lowercase hex BLENDITY_REFERENCE_ID
for one isolated process and checks BLENDITY_REFERENCE_V1 log records against
each saved file and job. A path render uses a separate PCG stream per pixel
and sample. There is no observed scalar seed or shared clock. CPU closures
without a complete ordered set of post descriptors report unknown filters.
Local animation state, unnamed transforms and unverified scene identity cannot
establish a lock. The caller must independently verify freshness, decode and
hash the files and retain the revision, binary and machine evidence.

An isolated CPU probe exercised the serializer and save checks with synthetic
jobs and bytes. Native execution, joined checks and CI remain with the Hub.
Three native regression cases cover opt-in boundaries, saves across edits,
paired hashes, unsupported output and filter order. Independent test engineering
and read-only review completed. Clang C++17 syntax checks passed for both
translation units. The reviewer approved integration pending native runs.
