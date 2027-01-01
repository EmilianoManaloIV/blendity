# 1684 Stabilize one-way Unity material ownership
- **Status:** in review
- **Authorization:** Owner requested checking all subsystems and fixing failures immediately. Local only.
## Acceptance
ArrayRooms1684, new Unity scene with VRCWorld only, showed Rejected transfer. Keeping local material after the first 15 meshes, despite exact saved assignments. Trace unpaired built-in Standard stamp validation through a second bulk update. Normalize redundant opaque tags before stamping when verified. Keep protection for artist edits, replaced shaders, deleted or changed assigned textures. Keep masked and transparent behavior. No global reset or loosening validation. Prove regression with failing baseline and passing Unity EditMode fixture. Report any remaining explanation separately.
## Ownership
|Role|Paths|
|---|---|
|Implementer|bridges/unity/com.blendity.livelink/Editor/SurfaceProfiles.cs, Editor/LiveLinkBulk.cs within same package only if necessary, Tests/Editor/BulkTests.cs, this spec and changelog.d/1684-material.md|
|Test engineer|same tests after implementer|
|Reviewer|read only|
|Hub|isolated Unity builds, desktop and package deployment|
No collision with desktop 1683 retest. Keep VRChat project, installed packages and original fixtures out of worker changes.

## Implementation and verification
The first unpaired surface uses SurfaceProfiles.TryGet through Translate1093. AssignMaterials records its state in RememberSlots. LiveLinkBulk.CommitAssets compares this snapshot before it accepts different material handles. BulkMaterial already cleared the override on newly constructed bulk materials. Moving that rule to SurfaceProfiles.Configure also covers the earlier surface that bulk delivery replaces. MaterialStamp now handles unused texture slots like LiveLinkProject.ProjectMaps. The original shader, slot, JSON and previously assigned texture checks remain in force.

The Unity EditMode cases in Tests/Editor/BulkTests.cs exercise the legacy surface followed by bulk import and replacement, including simulated Standard editor validation. The same test checks cutout and transparent tags. BulkAssetsKeepDestroyedAssignedTextureProtected checks deletion of an assigned map. The hub owns isolated baseline and candidate runs. Native confirmation of the gallery warning is pending.

## Native verification
Unity 2022.3.22f1 failed OPAQUE on the previous receiver and passed all 12 candidate cases (local-build/verification/audit1650/unity1684before.xml and unity1684.xml). Independent review approved. In the isolated ArrayRooms1684 scene, both reconnect (81 messages) and rebuilding after clearing the generated root (80 messages) showed 21 objects and 15/15 meshes, with no material rejection. Light intensity approximation remains visible.
