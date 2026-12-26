# 1100 isolated Unreal checks

Run `py -3 -B tools/ll125/tests/1100/test_contract.py` at the repository root for nine source checks. They cannot establish engine behaviour. The remaining checks require a Hub Unreal slot, a disposable editor project with the Python plugin and the joined receiver.

Run Unreal automation test Blendity.LiveLink.StaticAsset for the 1075 triangle, missing and degenerate channels, identity rejection and replay stamp.

1. Use a saved test map /Game/BlendityStage/Room. Connect two translated instances of a door frame with a 120 cm opening, three blocking boxes (jambs and lintel), two LODs, one material slot and UV0 only. Save an opaque material /Game/Materials/Brick. Keep two separate Gallery and Alarm trigger owners, one manually added collider and a local material override as controls. Record paths, transforms, channel responses and map state.
2. Select one transient preview outside Play. Run the following in the editor console.

       Blendity.Mesh.Copy /Game/Rooms v1/house/asset/mesh7 1 room7v1 generate classic /Game/Materials/Brick.Brick

   The command stages arguments only. Click **Copy selected mesh** in the Live Link panel for each test, including rejection cases. Save the level between successful copies. Repeat on the second preview with the same arguments. Label the resulting durable actors DoorA and DoorB. Expect one mesh package and distinct transforms. Undo and redo the second placement before labelling. Confirm the control components and their overrides are unchanged. In Static Mesh Editor inspect both LODs for UV0 and non-overlapping UV1, lightmap index 1 and three separate simple collision boxes. Run inspect_room.py from this directory with Execute Python Script. Save the level.
3. On the original UV0-only preview try preserve instead of generate at revision 2. Try /Engine/Rooms, /Game/../Rooms, an absent material, and translucent material with nanite. Reject each without adding actors or packages. Change just room7v1 to differentPayload at revision 1. Verify the prior package bytes and original references are unchanged. Repeat on a dirty asset. Check explicit nanite with opaque material and simple collision on a fresh revision. Verify the built mesh in the Nanite view on supported hardware.
4. With supplied UV2 on both LODs use preserve on a fresh revision. Compare every source corner against the supplied channel 1 and check generation disabled on both LODs. Include seams and asymmetric charts. Reject a nonfinite UV and a missing LOD1 UV2. Use an isolated map copy for these cases.
5. Close Blendity and the editor. Reopen the original map with no sender, rerun inspect_room.py and compare the logged path. Verify both distinct trigger owners persisted. Cook the map in the sandbox and package the project for Windows. For example, use the Hub-provided executable and project in PowerShell.

       & $UnrealEditorCmd $Project -run=Cook -TargetPlatform=Windows -Map=/Game/BlendityStage/Room -unattended -nop4

   Require exit 0 and no missing asset or transient reference warnings. In the packaged map walk a 68 cm diameter capsule through both doorways and into each jamb. Require clear passage and blocking jambs. Cross each trigger separately and verify only its own overlap callback fires. Record joined revision, engine version, exact commands, paths, before and after logs, cook log and callback counts. A cook alone does not verify runtime collision.

## Material and chart failure cases

Use a fresh revision and clean test map for each case. Check the failure message and verify no saved package, new actor or mutation to the two previous door references. Retry with the valid fixture at the same revision.

- Modify the saved Brick material without saving its package. Reject it even though its asset path resolves. Preserve the unsaved edit.
- Supply a saved opaque post-process material in classic mode. Its domain is unsuitable for a mesh surface.
- Use an opaque surface material whose shading model returns false from the installed engine's Nanite::IsSupportedShadingModel. Check rejection with nanite and success with classic on simple collision.
- With generate and no UV2, collapse every UV0 corner to (0,0) on LOD1 only. Inspect the generated channel. Require rejection if it is missing, nonfinite, outside the unit square or collapsed. If Unreal recovers valid charts, record that result and run the next forced failure.
- In the isolated debug harness, use an indexed render LOD with two channels and a valid first triangle. Set the final triangle's channel 1 coordinates to (0,0), (0.25,0.25), (0.5,0.5) after compilation and before BuiltCharts. Expect rejection for zero area even with distinct finite corners. Repeat with one NaN and then all zeroes. Keep this fixture separate from the source UV validation case.
