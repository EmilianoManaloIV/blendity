# 0820: Preserve authored surfaces on isolated Field mesh boxes

- **Status:** independently reviewed. Windows and WSL focused verification passed.
- **Authorization:** Hub assignment on 8546adb4, following the 0817 final-mesh diagnostic.
- **Requirements:** R-02, Q-01 and task 0745 criterion 2.
- **Decisions:** ADR 0176.
- **Implementation:** planning task for the geometry proof, then independent test and review.
- **PR:** Hub handoff.

## Goal
Carry authored UVs and render corner colours from a referenced mesh through native Field assembly when its source surface can be proved.

## Scope
Handle isolated additive axis-aligned boxes with eight positions and six rectangular sides, optionally triangulated. Scope each channel to an affine mapping on a proven side. Keep unresolved faces projected and preserve the material classifier.

## Likely files
| Owner | Files |
|---|---|
| Geometry | src/scene/blockout.{h,cpp} and src/scene/blockout_object.{h,cpp} |
| Verification | tests/test_blockout_piece_modifiers.cpp |
| Documentation | This spec, ADR 0176 and the round fragment |

The 0817 diagnostic also uses the piece-modifier test file. Work from the assigned revision and combine its independent fixture at Hub integration.

## Acceptance criteria
1. The referenced triangulated cube in 0817 retains its authored UV and corner colour beside a disjoint primitive. Both material paths and the primitive's scaled/offset UVs match the current finisher.
2. Separate face charts may disagree at a shared vertex. A continuous affine chart may vary across one side. A disagreement across an internal triangle edge falls back for the affected channel.
3. Missing references, ambiguous provenance and unproven output keep ordinary projection and material handling.

## Tests and checks to run
Focused Windows and WSL checks under Hub leases in scratch, then the affected group. This change writes attributes after geometry generation.

## Risks and edge cases
Malformed layers, conflicting colour names, joined operands, open or rotated shapes, and numerical uncertainty require conservative fallback.

## Documentation to update
Round fragment and ADR 0176.

## Outcome
Baseline 8546adb4. The 0817 assembled Field fixture recorded 13 checks and two failures, both for authored attributes. The evaluated operand and material controls passed. Its diagnostic and log are in C:/blab/0817-blockout-verification. The eight focused Field cases passed 2,146 checks on Windows and the same 2,146 on WSL. The wider Windows Blockout groups passed 19,166 checks. The suite reproduces the original authored UV and paint values beside a projected primitive and verifies affine chart seams, cached positions, independent channel fallback, conflicting render layer names and unchanged material overrides. Logs are under C:/blab/0820-field-surface. Coordinates must be exactly representable in float after placement, and uncertain or out-of-scope surfaces retain projection.
