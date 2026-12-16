# 0745: Apply modifier stacks to every Blockout piece

- **Status:** in review
- **Authorization:** owner approved the native in-process Unity and VRChat plan.
- **Requirements:** owner-approved plan and project engineering standards.
- **Decisions:** [ADR 0138](../decisions/0138-modifiers-on-a-blockout-piece.md) and [ADR 0176](../decisions/0176-field-surface.md).
- **Implementation:** independent implementation, test and review, coordinated by the Hub.
- **PR:** pending verified integration.

## Goal
Keep architecture and room pieces parametric while their native modifier stacks evaluate.

## Scope
- Enable ordered editable stacks on room, composite architectural presets, Intersect and opening pieces as well as primitives. Preserve positive solids, cutters, generated part roles and material provenance.
- Preserve stable piece identity, transforms, UV and corner colour channels and optional object inputs. Keep a valid previous result on failed evaluation and diagnose the piece or modifier.
- Verify preset families and openings, disabled and reordered modifiers, references, undo, reload, and headless rendering.

## Likely files
- `src/scene/blockout*`, `src/editor/blockout*`, Blockout use sites in Inspector and console as coordinated.
- `tests/test_blockout*` and a coordinated Blockout stress section.

## Acceptance criteria
1. Enable ordered editable stacks on room, composite architectural presets, Intersect and opening pieces as well as primitives. Preserve positive solids, cutters, generated part roles and material provenance.
2. Preserve stable piece identity, transforms, UV and corner colour channels and optional object inputs. Keep a valid previous result on failed evaluation and diagnose the piece or modifier.
3. Verify preset families and openings, disabled and reordered modifiers, references, undo, reload, and headless rendering.

## Tests and checks to run
Run focused Blockout tests, editor tests and Blockout stress in scratch. Compare the dependency-free and full-library paths under the project build policy.

## Risks and edge cases
Existing geometry combines synthetic contributions and uses mesh-based worker caches. Retain per-opening accessory and repeat behavior.

## Documentation to update
This spec and the round's changelog fragment. Record exact tools and upstream references with their verification.

## Outcome
Rooms, Intersect operands, and all nine architecture preset families run editable stacks. Invalid evaluations retain previous geometry in the tested cases. The Windows and WSL dependency-free `blockout_piece_modifiers` suites each passed 833 checks on the revised stack handling. The earlier Windows joined run passed 16,060 kernel, 108 opening and 1,023 assembled-stack checks. The Windows editor group passed 4,845 checks.

The follow-up computes a shared relative Array step from the entire preset or room after preceding modifiers. A rejected stack is attributed to its authored owner. A kernel rejection refuses an incomplete first build, and a failed rebuild retains the last valid mesh. The WSL focused suite passed 87 checks across preset bounds and scale, room cavity alignment, owner diagnostics, and kernel rejection. The Unity bridge treats a stack failure as a rejected job before it lands any mesh.

Full acceptance remains open for reference-dependent modifiers and cycles, UV and corner-colour transfer through final assembly, and the full-library stress checks.

Follow-up [0817](0817-blockout-verification.md) verified reciprocal authored Curve inputs and reproduced the separate Field corner-attribute loss, even on two disjoint pieces. Both material routes were preserved. The diagnostic is separate from the passing 979-check joined suite. [Task 0820](0820-field-surface.md) preserves attributes for a proven subset of isolated axis-aligned Field mesh boxes. General chart transfer for nonrectangular and intersecting Field surfaces remains open.
