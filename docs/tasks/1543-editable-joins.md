# 1543 Editable joins and Live Link repair

Owner approved. Private local 1.2.7. R-01, R-07.

Combine selected Blockouts into one editable object while keeping their shapes and handles. Restore reliable mesh updates from the game engine into Blendity.

# In scope

- Make **Join Blockouts** the default for Ctrl+J and the Blockout submenu. Combine only the selection into one editable Blockout. Keep each piece’s shape, placement, materials, handles and existing openings. Let artists choose which sections a new edit affects. Keep the other combine options available.

- **New cuts** automatically detect relevant sections and preview the affected geometry. Artists can override the targets for each cut. Existing openings stay scoped to their original sections when joined.

- Repair reverse synchronization from Unity into Blendity. Keep imported references untextured and prevent them from syncing back to Unity. Verify on isolated copies of the paired Unity and Blendity projects. Leave both originals untouched.

- **Reported failure.** No Unity meshes appear in Blendity. Reproduce this on the project copies. Trace a known Unity mesh from scene discovery through filters, pairing, transfer and import to visibility in the Hierarchy and viewport. Confirm the mesh appears once at the right position and scale, then check updates, deletion and reconnection.

- **Automatic pairing.** Pair matching projects automatically and remember the connection across restarts. If ownership is ambiguous, pause synchronization and ask which projects to connect. Test with copies that share identifiers with the originals. Never reroute an existing connection to a copy without confirmation.

- **Reinstall Live Link.** When the artist reinstalls, automatically replace changed package files even if the version number matches. First save and verify a complete backup for that project, including local edits and metadata. Offer one-click restoration. Distinguish builds by content and backup date. Keep the current installation intact if the backup fails. Keep the five previous installations per project. Remove the oldest only after a successful replacement and a verified backup.

# Reverse sync findings

Unity can receive Blendity objects over a legacy connection that cannot send meshes back. Reverse sync requires a paired session and support for both geometry and references. The active pairing for Sample Residence is unconfirmed. Check this before changing the connection. Preserve existing ownership links and avoid duplicate objects.

Unity can silently skip meshes when a snapshot exceeds 8 MiB. Test a small imported mesh and a large one separately. Check that incomplete updates never cause false deletions. Neither cause has been confirmed in the project.

# Implementation and testing plan

Run six workstreams in parallel. This chat coordinates shared files, project copies, builds and final verification. Assign each independent task to a separate worker as capacity allows. Give each shared file one owner. Record the source revision, evidence and unresolved failures for each handoff.

## A · Editable joins

1. Capture a baseline with adjacent rooms, a doorway, a curved room and nested pieces. Record shape, world placement, handles, materials and openings.

2. Build one editable Blockout from the approved selection. Preserve each piece’s identity and section. Leave unselected siblings and hidden pieces alone.

3. Test rotated, mirrored and scaled parents. If a transform cannot be preserved, name the conflict and leave the original scene unchanged.

## B · Cuts and editing controls

4. Preserve the original targets of existing cuts, room interiors and intersections. Today a cutter can affect every piece in its Blockout. Test that joining alone creates no new openings.

5. For new cuts, preview the detected sections. Offer current, selected or all sections as overrides. Test a doorway across two rooms and a nearby third wall.

6. Make Join Blockouts the default in Ctrl+J and the Blockout submenu. Keep Compound, Smart Combine and Boolean Union available where supported. Show any deliberate shape change before applying.

7. Combine A and B. Drag each original handle, undo and redo, then save and reopen. Check narrow windows, larger UI scale, cancellation, stale selections and mesh-only Ctrl+J.

## C · Sample Residence reproduction and pairing

8. Make isolated copies of both projects. Record the original files and pairing state. Keep test connections separate from the originals and confirm the active saved scenes.

9. Before changing the bridge, trace one existing Unity mesh and one small imported control mesh. Record counts and reasons at discovery, filtering, pairing, transfer, import and display. If the symptom does not reproduce, report that explicitly.

10. Automatically pair an unambiguous project and scene. Remember the match after restarting both apps. Show when a connection allows only one-way delivery and explain how to recover.

11. Test a copied project, conflicting ownership, a changed scene and a reconnect. Pause conflicting connections until the artist confirms the intended pair.

## D · Reverse mesh transfer

12. Build small and large test scenes independently of C. Include native Unity meshes, prefab instances, nested transforms, filtered objects and objects created by Blendity.

13. Test one mesh larger than 8 MiB and many smaller meshes that together exceed that limit. Transfer complete data in bounded batches. Report unsupported objects and incomplete transfers.

14. Keep the last complete state during an interruption. Test retry, repeated updates, visibility changes and confirmed deletion. A partial inventory must never remove an existing reference.

15. Verify each eligible object appears once in Blendity at the correct position, rotation and scale. Import only untextured geometry. Exclude scripts and gameplay components. Check that no reference returns to Unity as a duplicate.

## E · Reinstallation and recovery

16. Compare installed and bundled files, including two builds labeled 1.2.7. Keep the existing protection against unintended downgrades.

17. Save and verify the complete prior package, local edits and metadata outside the engine’s import folders. Record the project, engine, version, time and file hashes. Stop on backup failure.

18. Replace the package automatically on reinstall. Verify it loads and keeps the correct pairing. Simulate a failed replacement and restore the prior files.

19. Provide one-click restore. Test six replacements, then verify the five latest prior installations remain recoverable. Confirm another project’s backups are untouched.

## F · Integration and local delivery

20. Prepare independent checks alongside A–E. Agree early on section identities, project and scene identities, transfer completion and backup records. Prepare separate disposable fixtures for each writer.

21. After C–E pass separately, repeat the original Sample Residence case on the paired copies. Compare eligible Unity objects with visible Blendity references before and after edits, restarts, reinstall and restore. Record exceptions by object and verify the originals remain unchanged.

22. After A–D pass, join and edit rooms beside a Unity reference. Verify the reference stays separate and the joined Blockout exports once. Run focused compatibility checks for all four bridges where shared code changed.

23. Independently review the integrated revision. Fix failures and rerun affected tests. Build Windows Full and Lite from that revision in parallel where resources permit. Verify the packaged menus, handles, save and reopen, Hub launch and direct project opening.

24. After verification, back up the local blender-main installation, preserve custom files and update both editions. Repeat installed launch and editing checks. Restore the previous installation on failure. Report the backup location and distinguish native tests from offline checks.

# Acceptance criteria

The same rooms look unchanged immediately after joining, remain individually editable under one Blockout and retain their existing openings. A new cut affects only the previewed sections. The Sample Residence copies show eligible Unity meshes exactly once without sending them back. A failed reinstall leaves the previous package usable, and the five retained versions restore to the right project.

A connection indicator alone does not establish success. Record visible objects and exclusions, compare scene and package contents, and flag any missing native evidence before local delivery.

# Out of scope

Creating a pull request remains on hold.
