# 1699 Pack transferred Light Volumes for non-static receivers
- **Status:** in review
- **Authorization:** Owner requested VRC Light Volumes, complex non-static shading, and fix-as-found testing.
- **Requirements:** Q-05
- **Decisions:** Existing optional 3.0.1 package via reflection
- **Implementation:** Implementer
- **PR:** withheld

## Goal
Unity ArcadeLighting received 18 x 12 x 18, all three textures set but Light Volume Atlas None. Pack Light Volumes restored color on the non-static PBR teapot with the direct light off.

## Scope
|Owner|Files|
|---|---|
|Receiver|bridges/unity/com.blendity.livelink/Editor/LiveLinkLightVolumes.cs, related Unity volume tests, changelog.d/1699-volumes.md, this spec|
|Hub|scratch UI verification and installation|
|Investigation|read-only coefficient direction review|

## Acceptance
- Automatically perform the package equivalent of Pack Light Volumes after changed successful deliveries, coalescing updates. No repack on unchanged reconnect with a valid atlas. Recover missing atlas on reconnect.
- Scope to appropriate manager and scene, guard against invalid or unsaved scene, edits, absent package or API, and report failures without repeated log spam. Preserve unrelated volumes.
- Add regression coverage. Hub checks a red then blue bake through the UI with direct lighting disabled on a non-static curved receiver. No release.

## Implementation and verification
The bridge queues the manager once per editor callback after SaveBake, or when a matching CRC arrives with no atlas. PackVolumeAtlas checks the scene, registry and package readiness before starting the package coroutine. The installed 3.0.1 LightVolumeManagerEditorBackend.cs implements GenerateAtlas at line 409 and CanGenerateAtlas at line 712. The SDK fixture in BlendityVrcChecks.CheckAtlasQueue checks coalescing, startup, missing and wrong managers, and reconnect behavior. The fixture exits synchronously. Hub verification covers compilation, completion and visible color.

The per-texture Library receipt stays pending until the package persists a different base atlas. Failed or interrupted packing can retry on reconnect while the prior atlas is visible. LightVolumeManagerEditorBackend.cs lines 538–625 and LVUtils.cs line 107 show the delayed save and fallback. The SDK fixture uses two existing texture assets to exercise both outcomes without waiting for editor updates.

Version 1 packed receipts bind the manager GlobalObjectId, atlas GUID and texture CRC and fingerprint. Legacy CRC-only records schedule one pack. The package uses AssetDatabase.CreateAsset in LVUtils.cs line 121. The observer also accepts changes to the asset file when Unity retains the same object reference.

Volumes1699.log lines 10610–10621 showed Unity importing the atlas after the second update. The observer now checks every 250 ms for up to 30 seconds after the coroutine finishes. The SDK fixture keeps the prior atlas through two observations and confirms the new asset on the third.

## Desktop verification
ArcadeLighting in the isolated Unity 2022.3.22f1 project with VRC Light Volumes 3.0.1. Checked the 18 x 12 x 18 bake, three textures and Bake off. The non-static Utah Teapot array used Light Volume PBR with direct lighting disabled. Before the fix, manual packing was required and the wrong side turned red. After the fix the right side lit up. A blue rebake left the red view unchanged before save, then turned the right side blue automatically. The packed receipt persisted. Disabling the volume removed the tint without altering the static window lighting. Enabling it restored blue. Turning the local point light back on added red independently.
