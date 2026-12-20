# 0871: Fit compound colliders to evaluated geometry

- **Status:** in review
- **Authorization:** Hub assignment under the owner-approved Studio plan
- **Requirements:** R-01, R-02, R-03, R-08
- **Decisions:** ADR 0196
- **Implementation:** assigned worker with Hub verification and independent review
- **PR:** [#548](https://github.com/EmilianoManaloIV/blendity/pull/548)

## Goal
Preview and apply editable collision primitives that follow a static object's evaluated form without closing openings to meet a shape budget.

## Scope
- In scope are native authoring, Play, serialization, wire preview, replace and remove, and the read contract for 0868.
- Exclude engine-side bridge implementation, dynamic rigid-body decomposition and modifying render geometry.

## Likely files
- src/scene/colliders.h and .cpp, scene.h and .cpp, physics_jolt.cpp
- src/editor/world_kit.cpp, panels.cpp and editor.h
- tests/test_physics.cpp and tests/test_hci.cpp

## Acceptance criteria
1. Fit boxes, spheres and capsules in evaluated local space. Identify each part by object and persistent local ID. Expose padding, limit, part size and orientation and preview coverage, gaps and cost.
2. Keep manual edits on replacement. Never silently bridge an opening when over budget. Reject stale, degenerate and unsupported fits safely.
3. Commit as one Undo. Check cancellation, Redo, reload, negative and nonuniform scales, disconnected geometry and modifier changes. Old single colliders retain their previous behavior.
4. Check doorway clearance, posts, lintel and straight, L and U flights in Play. Existing tests and stress cases remain clean.
5. Inspector housekeeping with no preview must preserve the just-rendered Scene picture and allow idle frames to reuse it. Refresh Scene images and retained overlay records when preview wires change, are discarded or become saved wires, and when saved wires are removed.
6. Preserve [ADR 0145](../decisions/0145-keyboard-focus.md) keyboard routing. With the pointer over Scene, Tab from Add Component must walk the Inspector controls. Shift+Tab must return to that button, where Ctrl+K opens the palette. An active numeric editor keeps its normal keyboard ownership.

## Tests and checks to run
- Run the 0493 HCI tests for Tab over Scene with a focused button and a number field, plus the 0871 Inspector fixture.
- Repeat the 0871 Inspector fixture and the render group, including the split Scene/Game Low quality shadow case, console movement and ShowWireframe. Confirm the first moved frame has a Scene image and subsequent idle frames cost no renders. Check preview, cancel, Apply and removal with retained overlays.
- Hub runs the 0871 filter and physics, editor, blockout, asset and bridge groups on Windows and Linux, with Jolt and without libraries, then full CI per ADR 0134.
- Hub runs editor, modifiers_ngon and curved stress. Inspect scene wires and legacy bridge payloads.

## Risks and edge cases
Small gaps, ambiguous surfaces, reflected transforms, cost bounds, stale evaluated meshes and incomplete saves.

## Documentation to update
- ADR 0196, task evidence and changelog fragment per ADR 0123. Hub owns the decision index and 0868.

## Outcome
Source prepared. Independent static reviews checked the fit, ownership and fallback paths. Review led to refusal of overlapping shell bounds and removal of idle invalidation after manual edits. Hub build and runtime evidence pending.

At a3ec6f29 the Windows lightweight group run (build/run-a3ec/groups.log, lines 1494, 1518 and 2039) failed two idle render checks and the split-view Scene picture check. The Auto Colliders Inspector cleared the Scene cache on every edit revision, even with no preview. A focused correction and regression are pending joined verification.

The same run at line 6934 reported zero popups after Ctrl+K in the 0493 button fixture. Both Edit Mode assertions passed. The new Part limit and Padding number fields follow Add Component. Tab into either field starts editing, and the keymap correctly yields to it. Check the named button again before exercising its shortcuts. Joined rerun pending.

## Using Auto Colliders
Select one static mesh outside Play and Edit Mode. In the Inspector below Add Component, set Auto Colliders > Part limit (1 to 64) and Padding (0 to 1 local units). Preview Colliders draws amber wires. Inspect all openings, especially after padding. Check the shape count and the number of uncovered vertices among up to 512 sampled vertices. This estimate cannot guarantee continuous coverage or free passage. Edit a part's Center, Angles in degrees and Size, or Radius and total Height. Apply Compound or Replace Compound installs the set as one change. Cancel Preview discards the draft. Saved wires are green.

Manual changes stay with their source bounds. If a manual part loses its source, refitting stops. Undo the mesh edit or choose Remove Compound and confirm to discard the entire set. A disabled, stale or unsupported fit on a rendered static mesh can fall back to triangle collision in Jolt Play. Single Colliders take precedence. Without Jolt, the existing sphere simulation remains unchanged.

## Fit limits and evidence
- src/scene/colliders.cpp preview_compound uses the evaluated mesh, refuses pending evaluation and checks closed edge pairs. Maximum 65,536 positions and faces, 262,144 corners, 256 corners per face. Degenerate, tiny, overlapping shell bounds and over-budget inputs can be refused. fit_shell uses compressed coordinate cuts for orthogonal shells and a bounded 8 by 8 by 8 sampled fit otherwise. Round classification checks vertex radii and face centers. Thin and angled geometry can be missed. Axis-aligned boxes support mirrored and nonuniform transforms. Shear and nonuniformly scaled round primitives are refused.
- src/scene/scene.h CompoundColliderComponent owns one versioned record. src/scene/colliders.h compound_parts returns a validated local snapshot for owner g.id. Encode the unsigned 64-bit part ID losslessly. The ID uses the original local bounds and shape. Part rotations are local quaternions. Consumers must remove previously generated parts on invalidation and leave independent authoring intact. Legacy Collider, mesh export and single-message protocols are unchanged here.
- src/editor/world_kit.cpp draw_compound_tools and draw_colliders own the preview, explicit install and wire drawing. src/scene/physics_jolt.cpp fitted_shape builds one static compound using Jolt StaticCompoundShapeSettings. Checked against the installed Windows Jolt headers Physics/Collision/Shape/CompoundShape.h and StaticCompoundShape.h.
- tests/test_physics.cpp physics_tests adds six 0871 cases, including a connected extruded doorway, tapered mesh, nested bounds, array modifier, mirrored scale, sphere and capsule, round trip, invalidation, Inspector pointer input, one Undo and Redo. Play uses four simultaneous moving probes at a disconnected doorway and ordered dropping probes over straight, L and U tread paths. Stair support samples are discrete. A continuous player-controller climb and generated bridge payloads require separate joined verification.
