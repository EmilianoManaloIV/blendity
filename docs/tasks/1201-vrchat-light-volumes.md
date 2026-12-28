# 1201: VRChat light volumes

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 046 belongs to probes.
- **Requirements:** R-05, R-11, Q-03 through Q-06
- **Decisions:** ADR 0097 defines the native VRC volume, BLVS v2 files and Unity custom bake import.
- **Implementation:** probes worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Send a completed Blendity light volume bake to a compatible Unity project while retaining the destination's current bake when the source or package cannot be verified.

## Scope

Capture the owner ID, resolved world matrix, world rotation, grid and scene lighting key when the bake job is gathered. Bind a completed native SH payload to those inputs. Check that the source identity, grid, transform and payload still agree before transfer. Require both `lighting126=1` and `volumes126=1` from Unity. The latter attests installed `red.sim.lightvolumes` 3.0.1 and a compatible `SaveCustomProbesBaked` entry. Reuse the ADR 0097 wire and disk formats. Apply the task 1196 lighting policy and receiver override rules before writing in Unity.

## Likely files

- `src/editor/artist126/probes/a126_probes_1201.{h,cpp}` for provenance and transfer diagnostics.
- `tests/artist126/probes/a126_probes_test_1201.cpp` for deterministic source validation and ADR 0097 payload fixtures.
- The editor gather, landing and Live Link send call sites, and Unity package support and import checks, coordinated with Hub and Unity owners.

## Acceptance criteria

1. With both capability keys and a matching completed source bake, accept the owner, scene key, exact resolved transform, voxel grid and payload. Exercise Unity import through the package's native writer in a saved disposable scene.
2. Explain unavailable capability, unknown provenance, stale owner, scene, grid or transform, different payload, and unsupported Unity read-back. Refuse interrupted work and protect the last valid destination result. A missing bake may use the selected policy's supported local bake path.
3. Keep existing BLVS v2 data usable for preview. A legacy or loaded bake lacking capture provenance needs a fresh source bake for an enhanced transfer.
4. Exercise compatible, absent and mismatched Unity packages, a renderer and policy matrix, reconnect, and save/reopen as specified by the approved matrix. Supply results and unresolved cases to plan 048.

## Tests and checks to run

Use a known adaptive volume under a transformed parent, a small asymmetric native SH field, both negotiated flags, an ADR 0097 axis conversion and decode, then vary owner, lighting key, transform, grid, completion, or payload. Run focused isolated checks. Hub coordinates joined Windows and Linux checks and real Unity package verification.

## Risks and edge cases

Use a bounded grid and reject a singular or non-finite world matrix and invalid rotation. Check the resolved world matrix, including inherited transforms, even for an unchanged grid. Keep loaded bakes available to their existing preview readers. Track missing proof separately from rejected or stale data so a refusal preserves the destination result.

## Documentation to update

Use changelog.d/1201-vrchat-light-volumes.md with the relevant guide changes under ADR 0123.

## Outcome

The new source and test compile in the focused Windows Clang C++17 syntax check. The source fixtures cover negotiated acceptance, missing and incompatible package diagnostics, stale and incomplete results, axis conversion and saved BLVS v2 files. The joined runtime and real Unity import remain pending Hub verification.
Hub assigned src/editor/lighting.cpp for gathering placement and publishing verified native bake proof only on completed jobs. Verify the companion editor.h and Live Link hunks with a compiler overlay.

Independent test1201 and review1201 workers checked the candidate. The combined Linux harness passed 269 checks. Windows Clang syntax passed for modules, fixtures and the sender overlay. Apply the late-hello Unity guard and settings callback from the Hub request with the shared patch. Verify real mixed-peer delivery, package writes and recovery on the joined build.
