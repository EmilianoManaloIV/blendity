# 1174: UV channels

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 019 belongs to mesh.
- **Requirements:** R-02, R-04, Q-03 through Q-06
- **Decisions:** Apply existing ADRs. Record any new architectural decision before implementation.
- **Implementation:** mesh worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Keep corner UVs, split seams, normals, tangents and separate lightmap coordinates. Test a mirrored checker and deliberately different UV sets.

## Scope

Plan 019 covers uv channels. Coordinate with 017 Mesh identity. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/mesh`, `tests/artist126/mesh`, `stress/artist126/mesh`, `tools/artist126/mesh_checks`. Use only the relevant subset.

## Acceptance criteria

1. Keep corner UVs, split seams, normals, tangents and separate lightmap coordinates. Test a mirrored checker and deliberately different UV sets.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Sender implementation and evidence

Hub assigned src/scene/export.h and src/scene/export.cpp to this round. Compute tangents across material boundaries before splitting primitives. Add an optional Live Link tangent callback on ExportItem, include per-triangle tangent in the vertex split key and emit VEC4 TANGENT with the glTF V-flip sign. Keep other exporters unchanged. Check the GLB attributes alongside two UV sets. Use real Mesh corner data and separate lightmap UVs. Preserve split shading frames and tangent sign. Check mirrored seams, malformed layers and collapsed UVs with X-axis normals. Require finite orthogonal unit tangent fallback. Use src/editor/artist126/mesh/a126_mesh_*.h and .cpp with tests/artist126/mesh/a126_mesh_*.cpp. Route livelink.cpp wiring through Hub. Keep the existing GLB and deform protocol per ADR 0055. Hub verifies four-editor matrix and latency on joined binaries.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1174-uv-channels.md with the relevant guide changes under ADR 0123.

## Outcome

Implemented in `a126_mesh_channels.*` and `src/scene/export.h` and `src/scene/export.cpp`. The optional GLB callback computes tangents across material boundaries, then includes handedness in the vertex split and flips the sign for glTF V. `valid_baked_uv` verifies triangle corner addresses and finite UV1 values without collapsing splits. `triangle_tangents` emits per-triangle-corner MikkTSpace results using GLB corner coordinates and split normals. Project the tangent into the normal plane and keep its handedness, with an orthogonal fallback for collapsed UVs.

Windows Clang C++17 syntax compilation passed for all four sender modules with -Wall -Wextra -Werror. The independent mesh suite passed 297 checks in 19 focused Windows cases. The isolated harness used the production mesh and GLB exporter, the material factory body from material.cpp and fail-fast linkage for unrelated dependencies. No fallback executed. Review and joined verification are tracked in the Hub return for mesh. Four-editor acceptance is outstanding.
