# 0817: Verify Blockout reference snapshots and final assembly attributes

- **Status:** in review
- **Authorization:** owner assignment through the Hub, exact base 20823d51.
- **Requirements:** 0745 criteria 1 and 2.
- **Decisions:** [ADR 0138](../decisions/0138-modifiers-on-a-blockout-piece.md).
- **Implementation:** planning task traces the connected geometry path with independent testing and review.
- **PR:** local evidence only.

## Goal
Determine which authored reference and surface attributes reach the final native Blockout mesh.

## Scope
Inspect Fit Curve capture, dependency cycles, retained geometry and material, UV and corner colours after assembly. Limit any repair to a reproduced narrow defect.

## Likely files
| Owner | Files |
| --- | --- |
| 0817 | This spec, focused cases in tests/test_blockout_piece_modifiers.cpp and changelog.d/0817-blockout-verification.md |

## Acceptance criteria
1. Distinguish self-reference, indirect references to authored data, and unsupported geometry dependencies. Check snapshot independence and retention after rejection.
2. Identify the final face owner, material and corner values on an assembled fixture, distinguishing generated mapping from authored input.
3. Record exact verification limits for the Hub.

## Tests and checks to run
Use existing native fixtures and a focused final-assembly fixture. Send offline receipt before requesting a compile lease. Full-library builds are outside this assignment.

## Risks and edge cases
A modifier-stage mesh can retain attributes that assembly subsequently replaces. A reference to raw curve points can be independent of its target's evaluated geometry.

## Documentation to update
This spec and a verification fragment.

## Outcome
Exact engine revision 20823d51053fb833997b393e5cfe8d6ea5f8f1b2. The Windows dependency-free Release build compiled the changed test translation unit with the Hub bank flags and linked a private executable against its existing objects. Logs and the separate failing fixture are under C:/blab/0817-blockout-verification. The ordinary suite keeps only the reciprocal-reference regression.

- Reciprocal Fit Curve passed 19/19. Editing one curve updates the result. Removing its Curve component retains the previous mesh pointer and attributes the error to the querying piece. Reapplying the frozen snapshot produced the original bounds. Earlier evaluations populated its keys, so this assertion permits a cache hit. The test directly inspected both detached modifier captures; fresh post-removal evaluation with an empty cache remains unverified. See tests/test_blockout_piece_modifiers.cpp, reciprocal Fit Curve, and src/scene/blockout_piece_stack.cpp, snapshot_fit_length and blockout_piece_stack_note. The target provides authored points and a relative transform. Its modifier stack is never evaluated for this input (src/scene/curve.cpp, curve_dependency).
- Existing snapshot/self/undo passed 20/20, missing target/unsupported Boolean 5/5, and intermediate triangulated UV/colour cleanup 41/41. The separate Mesh Object loop fixture passed 12/12 (tests/test_blockout.cpp, �a loop through another Blockout�). resolve_mesh_piece and reaches in src/scene/blockout_object.cpp reject a reference back to the owning Blockout and bound the dependency walk. An opening repeat with Fit Curve is still refused by instance_refusal.
- Reproduce the separate Field failure by applying [0817-final-field.patch](../../tests/diagnostics/0817-final-field.patch) over the 0817 test change and filtering blockout_piece_modifiers by �assembled Field mesh�. The patch passed git apply --check. The diagnostic group ran 992 checks with exactly two failures. The isolated fixture ran 13 checks with two failures. Both authored owner IDs and both final material-slot paths matched. The triangulated operand retained the constant (17,31) UV and a valid corner-colour layer. The finished painted faces failed the authored UV and Paint colour checks. See assembled Field mesh.log and group.log.
- mesh_solid (src/scene/blockout_mesh.cpp) welds positions and emits triangle side labels. For ordinary mesh pieces these can identify an evaluated source face, while preset material labels can instead identify a class. ClusterResult and final concatenation in src/scene/blockout.cpp carry topology, owner, side and flatness. No per-corner correspondence survives. blockout_finish_mesh in src/scene/blockout_object.cpp selects class overrides and projects UVs on each output face. The two pieces in the reproduction are disjoint, so absence of an intersecting cutter is already insufficient to guarantee matching corners on Field. A narrower exact-face transfer would need proven corner correspondence and handling for mixed painted/unpainted faces and seams. This fixture does not establish that such a special case repairs the failing Field path.
- No production change. Task 0745 remains open for authored corner transfer. Crisp/full-library output, stress and Linux were not run in this assignment. The final normal-suite source differs from the tested diagnostic executable only by removal of the isolated failing fixture; no second compilation was requested after the Hub reclaimed its slot.
- Independent code review approved the verification-only handoff and identified the frozen-cache qualification above. The reviewer checked the fixture, patch applicability, runtime receipts and source boundary without a new build.

The joined Windows suite then rebuilt the normal dependency-free test binary with the reciprocal-reference case and passed 979 checks. The diagnostic patch applies to the 0817 milestone and remains outside routine execution. [Task 0820](0820-field-surface.md) adds a passing regression for the verified Field box subset on the integrated branch.
