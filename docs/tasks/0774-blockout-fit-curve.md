# 0774: Fit Blockout piece Arrays to a curve

- **Status:** in review
- **Authorization:** owner priority for modifier stacks on architectural pieces and the Hub's reference-dependent modifier assignment.
- **Requirements:** native Unity plan's standalone Blockout fixes and R-02.
- **Decisions:** [ADR 0138](../decisions/0138-modifiers-on-a-blockout-piece.md).
- **Implementation:** coordinated implementation and independent verification.
- **PR:** pending verified integration.

## Goal
Resolve a Blockout piece's Array Fit Curve against the authored scene and evaluate the result from a detached build snapshot.

## Scope
- Sample the referenced Curve's length in the Blockout piece's local space. Keep editable Fit Curve settings in the scene. Carry only a scalar Fit Length clone to worker builds.
- Include reference identity, curve content and relative scale or shear in the mesh build key. Reuse one captured stack across an architectural preset's generated operands.
- Report missing, wrong-kind, direct self or unusable Curve references on the authored piece. Preserve a prior evaluated mesh on invalid input. Apply to ordinary pieces, rooms and architecture.

## Likely files
- src/scene/blockout_piece_stack.cpp and blockout_piece_stack.h for detached modifier and key construction.
- src/scene/blockout_object.h for the job-owned stack's refusal and shared snapshot metadata.
- src/scene/curve.cpp and curve.h for the shared length sampler used by both Array paths.
- tests/test_blockout_piece_modifiers.cpp, task and changelog fragment.

## Acceptance criteria
1. Offset Array Fit Curve counts copies using the same length sampler and Fit Length math as standalone Array, including when the referenced curve is far from the origin. The authored fit type and target name remain editable.
2. Editing curve points or effective relative scale invalidates the relevant key and rebuilds. A captured snapshot remains self-contained after its target changes or disappears.
3. An invalid or recursive self-reference has a named diagnostic and does not replace a prior valid mesh. Undo or reassignment can restore valid evaluation.
4. All room and architectural operands share one curve length during their build. Existing offset arrays and opening repeats remain compatible.

## Tests and checks to run
Run the focused native piece suite with snapshot mutation, valid bounds, invalid-refusal and Undo regressions. Run the standalone opening group before publication.

## Risks and edge cases
Curve lengths read authored points rather than an evaluated mesh. This round detects direct self-reference and does not introduce general graph-cycle resolution for other modifiers. Doors and windows use separate repeat-placement logic and retain their Fit Curve refusal in this round. Unity does not yet expose editable curve references.

## Documentation to update
Task and changelog. Update architecture guide and Unity parity inventory via Hub when acceptance is verified.

## References
- [Native Curve sampler](../../src/scene/curve.cpp)
- [Standalone Blockout stacks](../../src/scene/blockout_piece_stack.cpp)

## Outcome
Windows joined Blockout piece and opening modifiers, animation, and assets groups passed 11,536 checks. The curve fixture includes a shared far translation and attached reference changes. Full-library stress remains pending.
