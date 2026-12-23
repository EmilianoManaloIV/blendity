# 0994 — Application-wide edge-case campaign

The owner requested tests for recurring editor failures alongside the active improvements. The release installer and the follow-up branch are separate test targets. Record the commit, configuration, test filter, skipped dependencies and failure evidence for every run. Scratch scenes only.

## Failure model and priorities

The initial reproduction used two adjoining rooms with a shared door. The cube control passed but both room previews failed. A whole-scene edit from a folder selection was found independently. Always include one unrelated object as a negative control. Exercise the same action from the Hierarchy, viewport or command path where supported. Check the underlying data after Undo, Redo and reopen, since drawing a preview alone proves little.

| Priority | Scope and operation | Required observation | Coverage |
|---|---|---|---|
| P0 | Select a room, two sibling pieces, nested folder, roots with descendants, mixed selection and inactive children | Explain whole-result scope, fit each result once, leave unrelated objects alone | 0991–0993, ac123_inspector, ac123_batch |
| P0 | Fit open and closed rooms, adjoining wall with door, detached rooms, shallow seams and over-budget inputs | Boxes stop at walls and lintel, feet pass through door. Reject ambiguous geometry without changing components | 0990, 0993, ac123_fit, ac123_voids, ac123_sweep, physics |
| P0 | Change source while preview or rebuild is pending, refuse an edit, delete or replace selection, cancel, reopen | Old work never applies to a new target. Previous valid data survives | ac123_jobs, ac123_editor, ac123_cache, blockout, 0993 |
| P0 | Rename, remove or replace an asset shared by instances. Reopen and recover interrupted saves | No silent replacement, dangling references or unrelated writes | 0996, assets, editor, source content and map imports |
| P0 | Apply transforms with shared mesh data, mirrored, unequal or zero parent scale and active modifiers | Unselected instances retain geometry. Handle singular transforms deliberately. Undo restores state | 0995, modeling, blockout_modifiers, animation |
| P1 | Switch projects or branches, cancel destructive work, reject corrupt snapshots, reload offline | Preserve the working project, selections and history or report recovery steps | editor, collaboration, assets, Live Link |
| P1 | Duplicate lights along a path, mirror parents, remove targets and rebake. Change material scale and neighboring surfaces | Viewport, render and bake agree where supported. Stable IDs, CPU fallback and sharp exported slots are explicit | 0986–0989, lighting, render, GPU, splats |
| P1 | Disable collision independently of visibility and repeat with moving bodies, missing colliders and scene replacement | No implicit contacts, free motion remains. Session state follows the scene | physics, animation, ac123_physics, ac123_export |
| P1 | Interrupt a gesture, change focus or layout, hide controls, reopen panels with partial state | No accidental commits or stuck gestures. Keep actions discoverable on narrow panels | input, HCI, sketch, board, sculpt, VR |
| P1 | Corrupt or delayed packets, reconnects, duplicate IDs, stale exported data and missing dependencies | Reject incomplete changes, report failures and preserve existing data | collaboration, livelink, ac123_wire, ac123_sender, ac123_export |
| P2 | Repeat builds, large scenes, rapid edit and cancel, memory and part limits | Bound work and refuse safely. Record environment-dependent or hardware-only checks separately | runner, ac123_budget, ac123_stress, blockout_join |

## Execution

1. Run focused reproductions on isolated fixtures. Fix confirmed failures and add a regression before closing each case.
2. Run the full registered test list on clean Windows full and Linux reduced builds. Include all registered groups, even those absent from the table. Separate overlapping tests that claim the same loopback ports. Compare failures against the unmodified baseline.
3. Check the exact revision of all staged work at integration. Audit skips, platform differences, coverage gaps and non-determinism. Verify UI controls with real clicks and inspect saved data independently. Do not infer external engine parity from native tests.
4. Keep the owner’s scene and installed copy untouched by test runs. Owner review remains required for merging the follow-up.

## Reference cases

[Blender on applying transforms](https://docs.blender.org/manual/en/latest/scene_layout/object/editing/apply.html) highlights shared data, parenting and modifier dependencies. [Unity on compound colliders](https://docs.unity3d.com/6000.0/Documentation/Manual/compound-colliders-introduction.html) motivates the child and root ownership checks. [Unity on asset metadata](https://docs.unity3d.com/6000.0/Documentation/Manual/AssetMetadata.html) motivates testing moved assets and persistent references. These are test prompts, not a claim that the products implement the same behavior.
