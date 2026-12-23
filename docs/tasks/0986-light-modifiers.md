# 0986: Procedural light placement

- **Status:** in review
- **Authorization:** Owner requested Array, path and flexible modifiers on lights. Hub assigned native editor, render and tests.
- **Requirements:** R-05, R-11
- **Decisions:** ADR 0205
- **Implementation:** project implementer

## Goal
Arrange emitters from one editable light without duplicating hierarchy entries or introducing another file format.

## Scope
Use the existing Array, Curve and Mirror components on a Light without a mesh or Blockout piece. Support fixed, fitted and radial arrays, path-relative orientation and mirror axes. Preserve mesh stacks, existing light properties and native Undo. Keep exported objects, Live Link, explicit scene objects and directional sky selection unchanged.

## Likely files
Editor panels, render_view, scene_view, scene_overlays, lighting and editor.h, scene.cpp and curve utilities as needed, tests/test_lighting.cpp, lighting guide and changelog.

## Acceptance criteria
1. Use Inspector > Modifiers on a light. Offer only supported additions. Preserve stack order, duplicate/remove, viewport and render toggles. Disable permanent mesh operations.
2. Scene, Game, final raster and traced renders and native light bakes evaluate the same local stack with the matching visibility flags. Preserve emitter properties and source identity. Distinguish generated bake slots without exposing them to Live Link. Show generated positions in the Scene view.
3. A path edit or modifier change invalidates light and bake results. Missing or invalid targets fall back safely. Cascade limits bound generated lights.
4. Test placements and direction, toggles, persistence, history and mixed mesh objects. Ordinary lights keep their original gather behavior.

## Tests and checks to run
Add offline lighting tests. Check WSL syntax, changelog and whitespace locally. Hub runs joined lighting, editor, render and stress checks.

## Risks and edge cases
Nonuniform transforms, missing curves, stacked growth, stale caches, CLI-added unsupported components, and platform lighting limits. Keep one directional sky reference.

## Documentation to update
Add user guide and fragment with README and architecture notes.

## Outcome
WSL g++ C++17 syntax checks passed on render_view, lighting, scene_view, scene, panels, scene_overlays, livelink and test_lighting. The changelog and whitespace checks passed. Hub owns joined execution, independent review, Windows, Linux and CI. Runtime and graphics checks remain pending.

## Review follow-ups
Under nonuniform or reflected parent scales, transformed frames now use the full linear world matrix and an orthogonal right axis. Translation-only arrays retain source orientation. Added tests for scaled parents and for loaded object IDs that occupy generated Mixed-light slots, including reverse traversal. Distinct bake blocks are reserved before gathering copies.

## Windows regression follow-up
The Hub's Windows round 506 run observed two light walks during a five-frame cube drag. Preserve the original interval for shared Scene and Game raster lighting. Split cached results only when an eligible light modifier differs between viewport and render. Verify both independent visibility directions against fresh pictures, then restore the shared walk count when the toggles match. Retain the existing performance thresholds and verify the focused run in the Hub build.
