# 0980: See advanced collider previews through walls

- **Status:** in review
- **Authorization:** Owner requested through-wall collider outlines. Hub assigned the advanced preview and the saved compound wire helper.
- **Requirements:** R-01, R-02, Q-04, Q-05
- **Decisions:** ADR 0196 and ADR 0202

## Scope

Default advanced previews to X-ray over the live Scene picture. Clip projected edges before division. Dim segments behind surfaces and highlight exposed segments. Preserve Collision only as a selectable isolated view and retain existing diagnostics. Honor Show Preview without mutating scene state. Expose a neutral green renderer helper for selected saved compounds. The Hub owns saved-wire selection and the basic preview.

## Acceptance

1. Solid and trigger wires use red and green respectively during preview, dim behind occluders and brighten in front. Hide suppresses the overlay and preserves pending edits.
2. Preserve scene pixels away from the wires and legend, depth and picking buffers. Reject invalid geometry. Collision only retains its isolated background.
3. Selected saved outlines use neutral green for both roles, with a dim pass followed by a depth-tested bright pass and exactly one owner transform.

## Checks and files

Update src/editor/ac123/overlay.*, controller and inspector, with Scene view integration as needed. Add raster and controller tests under tests/ac123. Verify changelog and whitespace locally. Hub runs integrated ac123_overlay, ac123_inspector and ac123_editor groups.
