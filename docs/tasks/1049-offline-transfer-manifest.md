# 1049: Offline transfer manifest

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Offer an explicit versioned companion manifest for file workflows. Map IDs to exported objects and profiles with a dry-run binding report. Document format limits.

## Scope

Own Offline transfer manifest within Transfer and engines. Start inputs from 1011, 1012. Additional acceptance inputs from 1014. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- src/scene/vg124/manifest.h
- src/scene/vg124/manifest.cpp
- src/editor/vg124/manifest.h
- src/editor/vg124/manifest.cpp
- docs/guides/volume-manifest.md
- tests/vg124/test_1049.cpp
- docs/tasks/1049-offline-transfer-manifest.md
- changelog.d/1049-offline-transfer-manifest.md

## Acceptance criteria

1. Round-trip a renamed object, repeated names, missing files and altered meshes. Ambiguous matches require repair. Ordinary mesh-only files never claim to carry runtime logic.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Transfer and engines acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Implementation contract and verification

Use an explicit .vgmanifest with versioned LF framing per published 1049 interface.
Require unique exported node tokens and nonzero content fingerprints supplied by the file adapter.
Match source to destination IDs only through unique tokens and equal fingerprints.
Reject duplicate or incomplete source data and truncated or oversized files without partial results.
Reuse vg1 sets for members and effective typed profiles. Expose unresolved profiles and geometry
as dry-run diagnostics. No scene mutation, handler activation or automatic mesh sidecars.
Check round trips with different destination IDs, duplicated tokens and targets, changed content,
missing companion or objects, invalid chunks, legacy empty scenes and profile overrides.
Independent test engineer and code reviewer follow implementation. Hub owns joined checks.

## Candidate evidence

The native console adapter uses preserved scene mesh IDs and blockout_mesh_hash.
Validate grouped AC2 trigger parts through installed_compound and fill a zero source
only in the exported copy. Follow Live Link resolution by retaining ordered IDs
and exporting Ready and Unbound payloads. See the [format guide](../guides/volume-manifest.md).

The independent test engineer supplied five cases in tests/vg124/test_1049.cpp
for native round trip and repair, profile and ID mapping, installed AC2 revision
handling, missing mesh companions and invalid input. The initial Windows Clang
C++17 scratch probe passed token remapping, missing, changed and ambiguous
objects and truncated input with the live 1008, 1011 and 1012 modules.
The AC2 and profile alignment followed that run. Joined vg124_1049 and editor
runs on Windows and Linux remain with the Hub.

Independent review identified missing diagnostics for singular boxes and
coplanar convex members. The revision uses 1017 SpatialIndex with an identity
owner transform to check enabled local shapes and tests both failures while
retaining the successful owner mapping. The file adapter must still validate
world transforms on the destination.

The revised Windows Clang C++17 probe passed the in-memory profile, mapping,
malformed record and analytic geometry checks using 1008, 1011, 1012, 1017
and the Blockout hull code. Syntax checks passed for both the editor adapter
and the complete test translation unit against 1020 scene storage. File IO,
installed AC2 and native save/reload still need the joined test executable.
