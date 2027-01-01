# 1677 Mesh lights in Unity lighting copies and bakes
- **Status:** in review
- **Authorization:** Owner requested subsystem testing and fixing discovered issues locally. No publication.
## Scope and acceptance
Lightmaps code checks only Kind light, excluding the mesh owner supported in 1676. Include genuine linked mixed owners across direct lighting validation, apply, release, reopen and isolated lighting copy. Reset linked output on the duplicate without mutating the original scene. Preserve local native, replaced or edited lamps and placements. Existing dedicated light and legacy helper behavior must remain intact. Exercise native EditMode using the disposable project and a saved copy. See ADRs 0250 and 0253.
## Ownership
| Role | Files |
| --- | --- |
| Implementer | bridges/unity/com.blendity.livelink/Editor/LiveLinkLightmaps.cs, Tests/Editor/LightPlacementTests.cs under that package, changelog.d/1677-mixed-bakes.md, this task |
| Test engineer | Same tests after implementation |
| Hub | Isolated Unity runs, builds and local bundle |
| Reviewer | Read only |
Independent of the desktop workflow. No changed schema, no rebuild of unaffected C++.

## Implementation and verification
DirectLamp in LiveLinkLightmaps.cs checks mesh light identity, source settings and generated placement ownership before any bake transition. SyncPlacementOutput refreshes placement stamps for mesh lights after the bridge writes bake output. The existing dedicated light path still uses its original ownership checks.
MeshBake1677 in LightPlacementTests.cs exercises direct validation, a multi-page gallery shared by a source and generated light, release after the last user, local edits and a saved lighting copy. The hub runs Unity EditMode and records the results here.

Native EditMode on Unity 2022.3.22f1 passed 37 of 37 cases in the isolated project, including all six MeshBake1677 cases. The initial run had two fixture failures. The copy test now accepts an empty serialized string for an absent stamp. The gallery test waits for the normal activation callback to repair owned color atlas mode before checking restored bindings, as in PageReuseTests.RefreshGallery. See local-build/verification/audit1650/unity1677.xml. Receiver SHA256 4046222B and test SHA256 D67425CC identify the tested files by prefix.

## Independent acceptance and review follow-up
ReleaseMeshLighting checks each lamp separately during last-page removal and scene-copy preparation. An artist change on one placement must preserve that lamp while releasing unedited siblings. New imports still validate the complete set. The copy regression covers both edited and unedited arrays.

RestorePages now includes a mesh with UsesLinkedBake even when its source reference is missing. MeshBake1677ReleasesSurvivingPlacementsAfterSourceRemoval saves and reopens the gallery after deleting the linked source, with and without a replacement. The surviving placement must revert, and a replacement must retain its native bake and intensity. The earlier 37-case result applies to the first candidate. The hub will verify the revised receiver A55CBDD9 and tests 10839215, including ten MeshBake1677 cases.

The broader Unity run in unity1679.xml passed 50 of 52 cases. Both failures compared transient Light.bakingOutput.isBaked across a scene load. The revised fixtures capture the full output after opening, before the copied scene is prepared or the activation callback runs, then compare that state after Live Link processing. Persistent artist settings and immediate release are checked separately. Receiver A55CBDD9 and updated tests 14DA1921 await the hub rerun.

Final verification supersedes the initial run. The Unity 2022.3.22f1 combined EditMode report local-build/verification/audit1650/unity1679.xml passed 52/52, including ten MeshBake1677 cases. The reviewed receiver and test hashes start A55CBDD9 and 14DA1921. Unity does not persist transient bakingOutput identically on reopen. The tests check saved artist values plus every output field before and after the bridge handles the loaded scene.
