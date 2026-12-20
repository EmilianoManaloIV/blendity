# 0832: Architectural Blockout tools

- **Status:** in review
- **Authorization:** Owner assignment for project workflow and architecture improvements, 2026-12-19.
- **Requirements:** R-02, R-07, R-08
- **Decisions:** ADR 0179
- **Implementation:** Dedicated workstream, separate test engineer and independent review. Hub joins shared files.
- **PR:** [#544](https://github.com/EmilianoManaloIV/blendity/pull/544)

## Goal
Give L stairs separate run, width, rise and landing controls with visible Scene handles. Add at least two new adjustable architectural presets such as a portico and a pergola.

## Scope
Preserve existing values, object IDs, modifier stacks, old scene defaults and topology safety. Expose dimensions in Inspector, console and scene drags with clear names and one Undo per gesture. Keep unrelated tools and project data intact.

## Likely files
src/scene/blockout* and related piece registration, src/editor/blockout*, tests/test_blockout*, docs/guides/blockout*.md. Coordinate editor entry points and Learn with the Hub.

## Acceptance criteria
1. Give L stairs separate run, width, rise and landing controls with visible Scene handles. Add at least two new adjustable architectural presets such as a portico and a pergola.
2. Preserve existing values, object IDs, modifier stacks, old scene defaults and topology safety. Expose dimensions in Inspector, console and scene drags with clear names and one Undo per gesture.
3. Verify distinct L-stair handles including independent runs and landing, both turn directions, undo/redo and round trip. Exercise both new presets at defaults and limits.

## Tests and checks to run
Verify distinct L-stair handles including independent runs and landing, both turn directions, undo/redo and round trip. Exercise both new presets at defaults and limits. Run the affected groups and editor on Windows and Linux, the full suite in CI and relevant geometry stress with a baseline. Use disposable projects.

## Risks and edge cases
Parameter changes may invalidate cached geometry. Cache signatures include new dimensions and generated parts keep stable owners.

## Documentation to update
ADR 0179, Learn, user instructions and changelog.d/0832-blockout-architecture.md with the README section under ADR 0123.

## Outcome
Implemented in the existing preset pipeline. Stairs L keeps its original enum value and Length, Flight Width, Total Height and Steps fields. Second Run defaults to zero (follow Length), Landing Extra to zero and Turn Left to false. Pulling either run separates the lengths. The five Scene handles use the existing drag transaction. Portico and Pergola append IDs 10 and 11 and share the existing Length, Height, Depth, Post Size, Thickness and Count fields. Generated operands carry the piece owner, dimensions and local placements into the existing stack cache. Incompatible canopy spacing gives a refusal before any part is emitted.

See [the editing guide](../guides/blockout-architecture.md) for controls and sample commands. The Windows editor with optional libraries passed 307 focused checks, including real drag input, Undo and Redo, serialization and legacy settings. The 100-piece benchmark replaces two filler columns with the new presets. Its Blockout checks passed (398), along with the worldlike control (6). See tests/test_blockout.cpp, tests/test_blockout_writeup.cpp and src/editor/bench_blockout.cpp.
