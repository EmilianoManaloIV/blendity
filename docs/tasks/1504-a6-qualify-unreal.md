# 1504: Qualify Unreal

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task A6 for local implementation
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Qualify Unreal as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for A6 is the behavior below. Dependencies include A2, L2, L3, L6, L7, R5, R7, I8.
- Exclude publication, deployment and unrelated changes.

## Likely files
- Unreal Private/BlendityReferenceInventory.{h,cpp}, BlendityLiveLinkModule.cpp, BlendityProjectSync.h, LinkCatalogStore.cpp, LinkCatalogWire.h, bridges/unreal/tests/Catalog126.cpp, LinkTextureReport.cpp, Tests/BlendityReferenceInventoryTest.cpp and Tests/BlendityJoinedReceiverTest.cpp, bridges/unreal/qualify_unreal.py and tests/test_artist_workflow.py. A2 retains the shared geometry applier, project sync and offer. Hub requested R4 referencePoll127 integration. A6 wires BlendityProjectSync.cpp and BlendityProjectWire.h with a shared patch against A2, adds BlendityReferenceWire.h, tests/ReferenceTransport.cpp and the missing Replay and Bulk qualification inputs. Hub owns editor integration.

## Acceptance criteria
1. Run the same suite. Distinguish a preview from a native lighting change and verify a disconnected bake is never overwritten.
2. Preserve native lights and disconnected scene actors through a fresh connection and changed source geometry. Verify mesh, material, transform and UV ownership after save and reload in a disposable map.
3. Return geometry-only native root placements in Blendity coordinates with stable placement and asset identities, layers and visibility. Omit generated ancestry and unsupported meshes. Partial coverage cannot confirm deletion.
4. Use the existing paired PNG and missing-preview controls. Show preview, import and recovery limits in the panel. Provide checked read-only CPU catalog bytes for a matching owner and inventory revision. Report dimensions and runtime byte estimates of current transient PNG copies. Never claim a native light build or an import override without evidence.

5. Advertise references127 only on paired hello. Validate current saved scene, scope, session, request and exact byte offset. Return at most sixteen 2048-byte chunks per poll from one immutable partial UTF-8 capture. Drop stale transfers on reset and reject false deletion evidence.

## Tests and checks to run
Exercise the acceptance case and a failure path in scratch. Run affected groups and relevant stress sections under hub coordination.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1504-a6-qualify-unreal.md

## Outcome
Local candidate on 5e67f8624. The reference reader uses the (Y, Z, X) axis order in BlendityLinkProtocol.cpp snapshot_json and R2 column-major metres. Visit accepts settled, saved paired scenes and reads native AStaticMeshActor roots with resident LOD0 only. The CPU reader caps a placement at 65,536 render vertices and 131,072 triangles. Always use R6 Partial. Hub transport, trusted revisions and explicit deletion evidence remain open.

FBlendityProjectSync::TextureReport reads transient BGRA8 copies via OwnsSlot. Keep the PNG-only offer. No TextureImporter override, atomic atlas receipt or native lighting build is implied. VerifiedMesh checks the saved catalog against the in-memory checkpoint and requests an exact inventory revision. These are Unreal FMeshDescription bytes. L6 preflight and L7 fresh geometry delivery remain sender responsibilities.

py -B -m unittest discover -s bridges/unreal/tests -p "test_*.py" passed 11 cases including refusal of skipped and stale reports. Pending Hub build and native slots for Catalog126.cpp and ProjectSync126.cpp with BlendityLinkProtocol.cpp, then py bridges/unreal/qualify_unreal.py <UnrealEditor-Cmd.exe> <joined-built-plugin-directory>. See Tests/BlendityJoinedReceiverTest.cpp, Tests/BlendityReferenceInventoryTest.cpp, Tests/BlendityLightingFilesTest.cpp and A2 SharedPreview. No native outcome inferred from script checks. No geometry operator or stress change.
