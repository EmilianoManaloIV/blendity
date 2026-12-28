# Unreal receiver checks

Run the portable protocol test during a Hub compile slot. From the repository root in a developer PowerShell, use

~~~powershell
$src = 'bridges/unreal/BlendityLiveLink/Source/BlendityLiveLink'
clang++ -std=c++17 -I "$src/Public" tools/ll125/tests/1099/receiver.cpp "$src/Private/BlendityLinkProtocol.cpp" -o "$env:TEMP/receiver1099.exe"
if ($LASTEXITCODE -eq 0) { & "$env:TEMP/receiver1099.exe" }
~~~

## Joined editor cases for an isolated project

1. Save two unlocked levels A and B. Place a native cube in each with tags BlendityLiveLink, BlendityId:42 and BlendityKind:mesh. Record object paths, world transforms, component materials and package dirty flags. Place a native SkyLight tagged BlendityKind:look too.
2. Connect manually to a scene with mesh 42, sky and a resolved volume group. After sync, expect one new transient mesh, one transient sky, and no baked volume. The native actors and package flags must match step 1. Trigger a second sync deleting 42. Only the preview mesh disappears.
3. Start another sync in A and change the current level to B before sync_end. Require a new hello, reject the old binding, and confirm no duplicate previews in A or changes to native actors in either level. Repeat with a different world. Save and reopen offline. Expect no preview actors.
4. In B after a completed sync, move the native cube without saving and request Bake or Update Blendity Volumes. Require a save warning, no new volume and no undo step. Save and lock B. Retry, expecting refusal. Unlock it and await a new sync.
5. Enter Play, send a transform and attempt a durable action. Require no updates to the editor or Play world during Play. End Play, verify fresh sync, and explicitly bake once on a clean level. Expect one durable volume, one Undo to remove it, and no automatic rebake on reconnect.

## Bulk and joined automation

Use an empty disposable Unreal project only. The tests create new maps, write an asset in /Game/BlendityStage and exercise Undo. Disable automatic discovery in the sandbox. Include the packaged Resources/livelink_stream.bin. Generate packets from the repository root before starting the editor.

~~~powershell
py -B tools/ll125/tests/1099/bulk.py D:/path/to/disposable/project
UnrealEditor-Cmd.exe D:/path/to/disposable/project/LinkTest.uproject -unattended -nullrhi -NoSound -BlendityDisposableMaps "-ExecCmds=Automation RunTests Blendity.LiveLink; Quit" "-TestExit=Automation Test Queue Empty"
~~~

The optional Probe1131.scratch marker in the project root enables saving the Room fixture if absent. JoinedReceiver uses a real loopback socket and a synthetic sender. Bulk uses the production framed stream, session matcher, resource application and receipt path on generated raw and RLE chunks. Run a coordinated live session separately. Without BLENDITY_BRIDGE_DUMP the LiveSession case is a no-op.

For an explicit RGB inspection, select a current linked static mesh with a confirmed binding and choose Inspect selected RGB atlas. The BMP is a tone-mapped page in Saved/BlendityAtlas. This does not override native GI. Blendity.Mesh.Copy with preserve uses the confirmed corner stream for channel 1 of LOD zero. Provide compatible authored materials and UV2 for additional LODs. Copy selected mesh creates a durable actor. Undo removes the actor, leaving the saved immutable asset available.
