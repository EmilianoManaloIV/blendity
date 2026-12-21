# 0868: Preserve compound collision across engine bridges

- **Status:** in review
- **Authorization:** owner-approved 1.2.1 implementation matrix
- **Requirements:** R-06, R-08
- **Decisions:** ADR 0196 and existing Live Link protocol
- **Implementation:** hub integration across the bridge and geometry teams
- **PR:** [#548](https://github.com/EmilianoManaloIV/blendity/pull/548)

## Goal
Keep openings usable when sending multiple collision primitives to an engine.

## Scope
- In: explicit compound snapshots, stable ownership, replacement and removal, engine export and replay checks.
- Out: automatic installation of engines, inferred physics on legacy clients.

## Likely files
- src/editor/livelink.cpp, scene export helpers, bridges/{unity,godot,unreal,blender}
- tests/test_livelink.cpp, engine replay fixtures

## Acceptance criteria
1. Deliver a doorway twice, edit and remove parts, reconnect. Verify part IDs, dimensions, centers, rotation and no stale children or deletion of manual components.
2. Compare supported export and Live Link routes including transforms, materials and baked lighting after reopen. Identify unavailable engines and metadata-only routes separately.
3. Legacy readers see no single blocking substitute. Stale geometry retires prior parts.

## Tests and checks to run
- Windows and Linux livelink, assets, editor and 0871 geometry groups, bridge replay suites where installed.
- Editor stress in isolated projects.

## Risks and edge cases
Coordinate mirroring, engine units, inactive parts, stale geometry, untrusted messages and older readers.

## Documentation to update
- changelog.d/0868-engine-compatibility.md and engine bridge guides.

## Outcome
Windows diagnostic build 85ab9adf passed all 43 targeted checks including both modifier settings on GLB export. Sources are the round 380 fixtures in tests/test_livelink.cpp, src/editor/livelink.cpp and the ColliderPart contract in src/scene/colliders.h (0871).

### Replay results on Windows

- Blender 5.2.2 loaded 70 messages and 23 objects with [the headless smoke test](../../bridges/blender/smoke_test.py). It stores compound metadata only.
- Godot 4.7.2 passed 51 checks in [the headless replay](../../bridges/godot/smoke_test.gd), including repeat, exact ID, offset, rotation, invalid input, manual children, replacement and reconnect. The recorded stream contained 70 messages.
- Unreal 5.8.4 compiled the plugin after the local variable shadowing fix in 27811229. Blendity.LiveLink.Replay passed without warnings under null RHI. This is an editor replay. Test packaged gameplay separately.
- [The standalone Unity reader](../../bridges/unity/ReplayCheck/ReplayCheck.cs) read all 70 messages. Both Unity 6000.6.7f1 and 2022.3.22f1 reported no valid headless license before running the editor tests. Collider application in Unity remains unverified.
- The Windows native 4a426bf3 Live Link doorway case passed 32 checks. After the export mesh matching fix, a3ec6f29 passed all 43 combined doorway and export checks on both Windows configurations. See `C:/blab/{full121,lite121}/build/run-a3ec/0868.log`. Live sessions remain open.

### Separate-process persistence check

At 7f4c6417 two fresh processes per engine used isolated local profiles and a synthetic doorway numbered 868. The first saved the receiver scene. The second reopened it, found the same object by ID, replayed the packet, moved the right post and removed the collider while retaining the manual child. Both saved files kept their original SHA-256 through the second session.

- Godot 4.7.2 restored the three collision shapes. Physics rays hit the posts and lintel, missed the opening and followed the replacement and removal.
- Blender 5.2.2 restored ownership and compound metadata. This check makes no claim about physics in Blender.
- Unreal's Live Link actors are transient. The Unreal result above covers replay only. These local receiver fixtures did not open a live connection.

Four fresh Godot 4.7.2 processes at 6c4812fb exercised repeated full sync and three successive saves. The receiver restored object 868, changed its blue cube to an orange cylinder, moved and rotated it and resized the compound. The last reload kept the manual child and the explicit removal of collision. Physics rays and the saved scene hashes passed. This used selected meshes and materials from the 70-message fixture with synthetic transforms and collider messages. See `C:/blab/bridge-persist0868/tmp3oi2brc1/receipts.json` and the adjacent logs.
