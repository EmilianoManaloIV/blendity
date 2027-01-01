# 1549 Live Link on save

Approved private 1.2.7 implementation. R-01 R-06 R-07. No PR.

Reduce lag in Unity, Unreal, Godot and Blender by keeping Live Link quiet when the scene stays the same.

# In scope

- Skip scene updates that would leave the destination unchanged.

- Avoid making a connected editor process the same data repeatedly.

- **Sync only on a successful scene save, in both directions.** Saving in Blendity sends changes to connected editors. Saving in Unity, Unreal, Godot or Blender sends eligible reference changes back to Blendity.

- Keep edits local until save. If an artist moves a wall several times, send only its final position. If the wall returns to its last synced position, skip the update.

- **Manual saves by default.** Turn on Include Autosaves per project to sync automatic saves of the main scene, including saves on exit. With this setting off, automatic saves on exit stay local. Recovery copies and temporary bake scenes always stay local.

- **Sync automatically on first connection.** Use the last scene save allowed by the project settings. Transfer only what the new editor needs. If the scene has never been saved, wait for its first eligible save. Keep later unsaved edits local.

- **Catch up automatically on reconnect.** For each connected editor, send only the differences it missed through the latest eligible save, including deletions. Skip intermediate versions and newer unsaved edits. If the saved state already matches, send no scene updates.

- **Resolve conflicts safely.** Merge compatible changes automatically. Ask before overwriting conflicting edits, including when one editor deleted an object the other changed. If both editors moved the same wall to different positions, keep both choices available for review.

# Current behavior

Blendity requests another reference snapshot two seconds after the last one finishes. All four bridges can rebuild unchanged data. The effect on editor lag still needs measurement.

All four bridges can read live objects. Blendity can finish saving after the artist has started another edit. To keep those edits local, the plan proposes capturing the exact version that was saved. Blendity also writes the main scene automatically on exit through a separate path.

# Proposed approach

Track the last saved changes each editor confirmed. Compare the next eligible save against that record. A change received from another editor should not bounce back when the recipient saves.

Replace repeated requests for scene data with save notifications. Keep connection checks and delivery confirmations lightweight. They should never trigger a scene scan on their own.

# Implementation and testing

The proposal has 40 tasks across ten workstreams. Start measurement, save handling, conflict rules and all four bridge investigations together. Prove a single saved wall move in Unity first. Each bridge team can build and test against the same examples in parallel.

After the initial sync, require zero scene payloads and zero full reference scans during a 60 second idle check. Ten unchanged saves must cause no scene payloads or redundant asset writes. Compare client processing time and save delays before and after.

Verify on copies of Sample Residence and native test scenes. After independent review, back up and update the local Full and Lite installations and bundled bridges. Leave the original projects unchanged. Keep the work private.


Start with one wall in a copy of Sample Residence. Save a move, keep editing, and reconnect Unity. Unity should receive the saved position once. The next unsaved move must stay in Blendity. Repeat in reverse with an eligible engine reference.

# Parallel delivery

The hub coordinates 40 tasks across ten workstreams. Assign independent work to separate chats as capacity allows. Use labels such as “Blendity 1.2.7 · E1 · Unity baseline”. Give each shared file one writer. Record inputs, dependencies, revision, test results and remaining risks in one index. Send completed work directly to the next owner.

**Start together.** A1–A3, B1, C1, D1, E1–H1, I1 and J1 can begin before the shared rules are final. Each engine team can prepare its test scenes and save examples independently.

**First integration.** Once A4 defines the shared messages, connect B2, C2 and D2 to Unity. Test one forward save and one reverse save before expanding the data types. The other three adapters can work against the same recorded examples in parallel.

**Finish together.** Run the four native suites on the same revision, then combine their results in J2. Reserve shared build machines and graphics tests only where needed. Fix failures with the owning team and repeat the affected checks.

# A · Measurement and shared rules

**A1 · Baseline.** Count scene messages, control messages, bytes, scans, geometry builds, asset writes and main thread time in each direction. Separate startup, idle, save and reconnect. Check the two second requests in reference_session.cpp and the live scene path in livelink.cpp.

**A2 · Fixtures.** Prepare an empty scene, a dense scene and isolated Blendity and Unity copies of Sample Residence. Record source hashes. Include Room (4), Bathroom, a shared material, a lightmap, a collider and a native prefab.

**A3 · Delivery rules.** Define project, branch, scene, client, object and asset identities. Specify saved revisions, changed fields, deletions, completion receipts and retries. Keep ordering independent of display names.

**A4 · Shared examples.** After A3, give every team examples for first connection, a one-field edit, no change, a missed deletion, lost confirmation and conflicting edits. Negotiate support before sending new message types. Show an upgrade notice for incompatible bridges and pause affected transfers.

# B · Capture successful saves

**B1 · Save paths.** Trace explicit Save, Save As, Save All, background completion, closing, recovery, migration and bake staging. Identify which event proves each write succeeded. Start in editor.cpp and project_home.cpp.

**B2 · Saved version.** After B1 and A3, capture the scene version actually written. Keep a second edit made during the write private. A canceled or failed save must leave the last eligible version available.

**B3 · Project settings.** After B1, default Include Autosaves to off. Apply it to actual automatic scene writes and automatic exit saves in both directions. Explicit Save on close counts as manual. Temporary backups never count. Test two projects with different settings.

**B4 · Assets and paths.** After B2–B3, include the saved versions of referenced materials, images, bakes and other dependencies. A standalone asset write waits for an eligible scene save. Hold incomplete dependencies for retry. Keep Save As separate from the old scene and respect existing pairing rules.

# C · Send only changed data

**C1 · Inventory.** Trace existing filters for transforms, meshes, instances, materials, textures, lights, probes, animation, colliders, hierarchy and deletions. Identify any work done before a duplicate gets dropped.

**C2 · Compare per destination.** After A4 and B2, compare the saved state to what each destination confirmed. Compare the values the receiver uses. Ignore timestamps, temporary IDs and harmless serialization differences. Reject repeated updates before encoding heavy data.

**C3 · Dependencies.** After C1–C2, send a plain move as a transform. Rebuild only outputs that actually depend on the change. Transfer a shared texture once and reuse it. Test a wall edit that changes an adjoining surface and collider.

**C4 · Quiet connections.** After C2 and D2, remove periodic scene requests on supported bridges. Keep only required connection, acknowledgment and recovery work. During idle, verify that neither side scans the scene, rebuilds assets or queues empty updates.

# D · Delivery and recovery

**D1 · State.** Define the last eligible saved scene separately from each client’s confirmed state. Keep the minimum durable data needed to recover after restart. An excluded autosave must never replace the eligible version.

**D2 · First connection.** After A4, B2 and D1, compare what the client already has and send only missing saved content. Wait if no eligible save exists. If saved content cannot be verified, request a fresh save. Never substitute live edits.

**D3 · Reconnect.** After D2 and C2, collapse missed saves into the latest difference for that client. Retain unconfirmed deletions and protect locally edited objects. If state is uncertain, compare inventories before resending content.

**D4 · Interrupted saves.** After D3, apply dependent changes together. Confirm only after successful application. Retry missing parts with delays and a limit. Repeated or late deliveries must never duplicate objects, undo newer edits or repeat asset writes.

# E · Unity

**E1 · Baseline.** Trace LiveLinkClient.cs, NativeReferences.cs and NativeBake.cs. Measure renderer scans and payload creation on the copied project while idle.

**E2 · Save event.** After A4 and B1, use successful saves of the paired scene. Exclude temporary bake scenes and unrelated additive scenes. Prove that moving an eligible prefab after saving cannot change the pending payload.

**E3 · Apply changes.** After C2 and D2, preserve GameObjects, GUIDs, local components and custom collision meshes. A transform update must leave mesh assets and lighting untouched. Exclude generated objects from reverse updates.

**E4 · Native proof.** After E2–E3, C4, D4 and I3, run the common checks in Unity 2022.3.22f1. Confirm one billiard prefab reference, clear passage through the joined rooms, correct colliders and stable asset write times after two reconnects.

# F · Unreal

**F1 · Baseline.** Trace BlendityReferenceWire.h and BlendityReferenceInventory.cpp. Measure actor enumeration and confirm the existing request parser’s field count.

**F2 · Save event.** After A4 and B1, identify completed saves of the paired map and participating level content. Test Save All, external actors, autosaves and unrelated package saves.

**F3 · Apply changes.** After C2 and D2, reuse stable actors and mesh assets. Preserve local components. Confirm that unchanged content leaves packages clean and that generated actors cannot return as native references.

**F4 · Native proof.** After F2–F3, C4, D4 and I3, run the common checks with a multi-level scene. Verify stable actor counts, transforms, materials, collision and recovery after a level reload.

# G · Godot

**G1 · Baseline.** Trace plugin.gd and native_references.gd. Measure scans and identify references that still read live transforms after a save.

**G2 · Save event.** After A4 and B1, capture only the saved scene and relevant dependencies. Test multiple tabs, inherited scenes and resources shared by two scenes.

**G3 · Apply changes.** After C2 and D2, reuse nodes and resources. Preserve local overrides. Confirm that imported changes and editor reloads cannot trigger an echo.

**G4 · Native proof.** After G2–G3, C4, D4 and I3, run the common checks. Reopen the project and compare node counts, materials, transforms and collision shapes.

# H · Blender

**H1 · Baseline.** Trace sync126.py and measure object enumeration, evaluated mesh extraction and reference payload creation.

**H2 · Save event.** After A4 and B1, use successful file saves for the paired scene. Test several scenes in one file, Save As, recovery files and canceled saves. Avoid reading later live edits.

**H3 · Apply changes.** After C2 and D2, reuse objects, mesh data and materials. Preserve intentional instances and local modifiers. Prevent generated objects from returning as native references.

**H4 · Native proof.** After H2–H3, C4, D4 and I3, run the common checks with shared meshes and collections. Verify stable object counts, data sharing, materials and saved transforms.

# I · Conflicts and artist controls

**I1 · Ownership.** Document which properties each bridge can write. Keep native references one way and preserve existing branch review, explicit exclusions and deletion protections.

**I2 · Merge.** After A4, D1 and I1, compare each side with the last common state. Merge independent changes. Protect local unsaved work. Hold incompatible edits and delete-versus-edit conflicts together with affected dependencies.

**I3 · Review.** After I2, show one concise review with the object name, conflicting property and both values. Leave independent updates running. Recheck before applying a choice. Canceling keeps both versions safe and the conflict pending.

**I4 · Usability.** After B3 and I3, verify Include Autosaves, waiting for save, pending changes and recovery notices in compact windows. Check keyboard access. Show one actionable issue for a repeated failure.

# J · Verification and delivery

**J1 · Shared checks.** Prepare the cases below from A1–A2. Include a deliberate duplicate and a deliberately missed edit so the tests prove they can detect both failures.

**J2 · Integration.** After E4–H4, I4 and J1, run one scene with two simultaneous clients. Disconnect one, save several times and reconnect it. Confirm the other client receives no replay. Test restarts, branch switches and an older bridge.

**J3 · Independent review.** Review the same revision for missed saves, duplicate traffic, unintended deletes, partial updates and UI access. Fix failures and repeat affected checks. Record native results separately from simulations.

**J4 · Local delivery.** After J3 passes, verify both Windows editions and all four bundled bridges. Back up the local distribution, preserve custom files, check Hub and direct launch, then repeat the save and reconnect tests after installation. Restore the backup if verification fails. Keep original projects untouched. No PR or public release.

# Common acceptance checks

**Idle.** After initial work settles, observe 60 seconds with no edits, then ten unchanged saves. Require zero scene payloads, full reference scans during idle, unnecessary client rebuilds and redundant asset writes. Log essential control traffic separately.

**Save.** Drag a wall repeatedly, cancel, undo back to the saved position, and save unchanged. Expect no scene payload. Save a real move and expect one logical update per affected destination. Saving the recipient without a new edit sends nothing back.

**Isolation.** Test a second edit during a slow save, a failed save, autosave on and off, exit saves, temporary bake files and a never-saved scene. Only eligible successful saves can reach another editor.

**Recovery.** Cut the connection mid-transfer, lose a confirmation, restart and reconnect twice. Verify final content, deletions, local edits and object counts. No stale overwrite, duplicate asset or second application of a completed change is acceptable.

**Performance.** Compare the same scene, machine and edit sequence before and after. Report idle CPU, message counts, bytes, main thread time, asset writes and time from save to visible result. Report median and 95th percentile across repeated edits. Investigate any increase in save stalls or missed updates before delivery.