# 1031: Mesh-only region detection

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

For edited bakes, joined meshes and imports, seed bounded interior searches from user points, optional faces and temporary portal cuts. Offer manual draw or fit where no enclosure is reliable.

## Scope

Own Mesh-only region detection within Blockout and baked regions. Start inputs from 1008. Additional acceptance inputs from 1009. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- src/scene/vg124/inference.h
- src/scene/vg124/inference.cpp
- tests/vg124/test_1031.cpp
- docs/tasks/1031-mesh-only-region-detection.md
- changelog.d/1031-mesh-only-region-detection.md

## Acceptance criteria

1. Test open roofs, exterior leaks, nonmanifold seams and narrow halls. Distinguish inferred, uncertain and unresolved. Refuse silent whole-building bounds. Cancel expensive work cleanly.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Blockout and baked regions acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Implementation contract and focused cases

Use the one-point API in src/scene/vg124/inference.h. Work in owner-local coordinates on an immutable Mesh. Compress sorted wall and temporary cut coordinates into cells, block crossings at covered surface patches and flood only from the seed. Accept axis-aligned rectangular walls including paired coplanar triangles. Fail closed on unsupported geometry. Use geometric edge incidence for seam ambiguity, including split vertex imports. Never fill gaps by tolerance. Explicit face seeds on a surface use winding normal. Return disjoint boxes, never replace a union with its bounds. Bound preprocessing, cell count, surface work and output. Poll cancellation throughout and discard partial results.

Test a narrow closed hall, face seed, two connected rooms with and without a portal cut, missing ceiling, exterior gap, duplicate wall, malformed indices, empty mesh, nonfinite seed, exhausted budget and cancellation. Require owner and echo revision. Only Inferred may provide boxes. Uncertain indicates leaks or ambiguity. Unresolved covers invalid or unsupported input and budgets. Include manual draw or fit guidance on failure. The Hub runs joined tests and editor checks. Independent test and review roles follow implementation.
Require opposing edges of a portal cut to be supported by mesh surfaces. Refuse detached cut-only enclosures. Treat touching, split-vertex shells as uncertain when the original closed components cannot be established.

## Verification and handoff

The focused MSVC C++17 runner passed nine tests with 263 checks. Independent review identified a detached enclosure made entirely from cuts. Portal edges now need mesh support, and the detached enclosure and touching split-vertex shells have dedicated regression tests. Ambiguous touching shells without shared topology require manual review. Unsupported faces anywhere in a mesh prevent inference. No mesh, collider, history or stored scene data is modified.

The generator can pass an owner-local seed from one selected mesh. Face and temporary cut inputs are available to API callers. The editor owner handles those controls and the snapshot check before applying a preview. Joined Windows, Linux and editor runs remain with the integration Hub.
