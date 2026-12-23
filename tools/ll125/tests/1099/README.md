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
