# 1676 Independent lights on mesh owners
- **Status:** in review
- **Authorization:** Owner requested non-decal audits and fixes. Keep local.
## Acceptance
The mesh kind wins over Light when a mesh has both components. Receive1094 must create a persistent Light for this case when the sourceEnabled light row arrives, after placement validation. Preserve existing locally created or edited lights and placements. Remove only matching link-owned lights and copies on explicit hasLight false for the mesh. Do not touch absent fields on legacy senders. Ensure ordinary light-only objects and enhanced emitters continue to work. Verify persistence on scene save/reopen, disabled state, deletion and local edit protection with Unity EditMode tests.
## Ownership
| Role | Files |
| --- | --- |
| Implementer | bridges/unity/com.blendity.livelink/Editor/LiveLinkWorld.cs and Tests/Editor/LightPlacementTests.cs, changelog.d/1676-light.md and this task |
| Hub | src/editor/livelink.cpp after round 1675, tests/test_link_history_session.cpp, native and application builds |
| Test engineer and reviewer | After implementation |
Sender contract: a mesh object row carries hasLight true or false, updated when light presence changes. Light row with sourceEnabled is the authority to create an absent component. Use existing ownership checks and no new marker fields. No architectural changes.

## Unity implementation
Receive1094 validates placements before adding a persistent Light on an existing mesh. The previously saved placement stamp protects a component removed in Unity. RetireMeshLight uses StillLinked and HasPlacementEdits to guard removal, and RetirePlacements to preserve local children. The implementation follows ADR 0250. The scene-copy bake reset in LiveLinkLightmaps.cs still checks for a light-only kind. That behavior is outside this task.
## Verification
The hub runs MeshLight1676 and existing LightPlacementTests in an isolated Unity project. New cases cover a disabled light, persistent copies through reopen, repeated updates, removal and re-addition, native edits and malformed placements. See combined results below.
Review follow-up. Hub owns Runtime/BlendityLink.cs and Editor/LiveLinkWorld.cs for explicit saved mesh lamp identity and serialized settings. Refuse ambiguous local replacements or changed settings on reload. Test lost session stamps, local edits and replacement.
## Native and combined results
The combined Windows build passed 6,505 focused checks in each flavor including 70 for the mesh owner session. Linux 1,275 checks with the harness on filter 1676. Unity 2022.3.22f1 EditMode passed 21 cases with the exact receiver, including removing a mesh light after a shadow bias edit and session loss, preserving a replacement, persistent poses, probes and invisible helpers. First compile on the expanded check failed because EditorJsonUtility lacked a namespace, corrected to UnityEditor.EditorJsonUtility. Evidence in local-build/verification/audit1650/unity1676.xml, linux1676-combined.log and *-1676-1676.log. The generated placement fingerprint in Editor/LiveLinkApplier.cs also includes serialized settings under a mesh parent. See ADR 0253.

Independent review approved LiveLinkWorld.cs 73FC029A after ownership correction. No publication requested.
