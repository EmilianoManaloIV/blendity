# 1642 Decal audit
- **Status:** in review
- **Authorization:** Owner approved the decal test plan. Local verification only, no publication.
- **Decisions:** ADR 0251 and 0252
## Goal and scope
Hub. Own decal_state.h, decal_editor.cpp, test registration, build and delivery. Policy int policy=0 (preview wrapped fallback, commit only after explicit approval via bool fallback_approved=false), 1 pause, 2 skip. Evaluate geometry before UV validation. Retain last valid output on pause. Add production/fault tests.
## Acceptance and testing
- **A1** Confirm the recovered 1.2.7 source, Full and Lite hashes, bridge versions and existing modifications. Preserve the original checkout, installation and projects.
- **A2** Create isolated projects and a shared evidence index. Record fixture versions, camera views, expected surfaces and allowable pixel differences before comparing results.
- **A3** Run the doorway case first. Save a minimal reproduction for each failure and identify whether it first appears in the editor, saved data, sender or receiver.
- **A4** Agree on stable target identities, per-decal policy, attachment data and undo behavior. Verify older scenes load without adding decals, components or changes to unrelated objects.
- **D1** Cross planar, conforming, cylindrical and spherical placement with both outputs. Check color, opacity, normal, roughness, metallic, ambient occlusion, height and emission individually and together.
- **D2** Test missing, tiled, mirrored, overlapping and unique UVs. Confirm generated UVs preserve original files, unused slots, shared materials and secondary lightmap coordinates.
- **D3** Exercise all three incompatible-surface policies on the same mural. Preview names and affected areas, verify cancel leaves the scene untouched and confirm per-decal choices survive reload.
- **D4** Order, hide, freeze, move and remove overlapping layers. Change material assignments, tint, roughness and vertex positions between steps. Preserve those edits and remove only the intended mark.
- **E1** Establish fixed workloads for a furnished interior, dense weathered prop and animated character. Include distinct and reused images, stacked 512–4096 pixel maps and the prior 1,000-panel comparison.
- **E2** Measure first placement, interactive updates, frame stalls, memory, saved file sizes, first and repeated saves, and transferred bytes. Compare the same scenes before and after repairs. Investigate regressions and document the tradeoffs.
- **E3** Interrupt a large preview with rapid edits, a newer save, undo, target removal and project switching. The latest valid change must win. Check for leaked jobs, stale files and unrelated rebuilds.
- **E4** In capped disposable processes, inject invalid triangles, missing images, truncated files, failed allocations and interrupted writes. Verify a clear error, an intact prior save, clean reopening and no partial transfer. Avoid exhausting the host machine.
- **H1** Capture the saved placement, movement, unchanged save, mode switch, removal, undo and reconnect sequence. Unsaved edits send no geometry. Unchanged saves send no redundant asset payloads.
- **H2** Replay representative architectural and organic scenes in Unity, Unreal, Godot and Blender. Compare object counts, orientation, material channels, UVs, lighting and collision. Mark unsupported effects and visual checks separately from transport results.
- **H3** Inspect source and destination views from matching cameras. Test local material edits, retained mesh identities, removal and scene reopening. Confirm no empty helper objects or accidental colliders.
- **H4** Use an isolated Unity project for VRChat Build & Test. Verify both decal modes at spawn, oblique angles and close range. Test movement against the underlying wall and through an opening. Add VRChat components explicitly only where required. Never upload.
- **I1** As each issue appears, preserve the smallest reproduction, rank impact, add a failing check, repair the owning subsystem and rerun the case. Give data loss, crashes and incorrect saves priority.
- **I2** Run independent acceptance and review on the combined candidate. Repeat affected Windows and Linux groups, geometry stress, command coverage and narrow UI checks. Document any remaining failures or blocked checks.
- **I3** Verify Full and Lite in scratch projects. After verification, back up both installed binaries, update the local blender-main distribution and confirm installed hashes and startup. Restore the backup on failure.
- **I4** Deliver the results by fixture and destination, including before and after views, timings, open limitations, reproduction scripts and rollback location. Keep work local without a PR.
## Evidence
Hub runs joined Windows and Linux tests on scratch projects. Keep independent results in this task and changelog.d/1642-decal-audit.md.
## Local audit results
Windows Full 9,921 and Lite 9,930 checks passed. Linux passed geometry 8,186, material 44, editor decals 333, access 138, attachment 634 and architecture 521. The broader Windows editor suite passed 5,755 checks on the pre-recovery candidate. Command coverage reported 402 entries and zero empty, with one widget without label-driven coverage. See local-build/verification/audit1642. Independent review identified recovery, occlusion, motion and save issues. The two targeted recovery cases and per-pass validation cache were approved on recheck. External edits to a verified image during a single batch are only checked for file existence.

The architectural regression measured 1.84089 square metres through a 1.8 opening before repair. All ten stress cases had zero reported problems and no replaced outputs on repeat. The previous 1,000-surface first saves took 882/867 ms for wrap/UV. Verification initially raised that to 1,074/1,070. After validating identical output hashes once per pass, two runs measured 935/946 and 955/945 ms. Repeated saves measured 69/268 and 68/65 ms. The cause of the 268 ms outlier is unknown. Two 4K UV layers took 9.31 seconds initially and 4.82 ms on repeat. The first 1,000-surface saves remain slower than the baseline.

The saved planar placement, movement and deletion replay passed in Unity 2022.3.22f1, Godot 4.7.2, Blender 5.2 and Unreal 5.8. Unreal reported three deferred texture warnings. Unity and Blender captures show the same quadrants. All four native receivers passed again on the final captured wire. The existing local VRChat gallery showed both images in the same orientation at spawn. It does not qualify the complex fixtures in-engine. There was no new VRChat build. No PR or public upload.
## Remaining scope
Complete UI-only interior and organic workflows, native picker and assistive technology, all-engine complex fixture rendering and collision, VRChat client walkthrough, dense animated workloads, peak memory and forced allocation/write interruption under a capped process remain unverified. Missing/truncated input, damaged output, preview supersession and saved recovery were exercised. Four isolated Linux processes with 8 GiB virtual memory limits passed 44 checks including damaged input and output, missing images, stacked deletion and invalid geometry. No forced allocation failure was injected. Both installed binaries passed hash and startup checks. Rollback is in local-build/rollback/20261231-013804.
