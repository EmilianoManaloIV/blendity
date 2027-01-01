# 1679 Retire the wrapped graphic after a confirmed UV conversion
- **Status:** in review
- **Authorization:** Local decal stress and repairs requested by owner. No PR.
## Reproduction and acceptance
Changing a previously sent Wrapped Mesh to UV Texture clears the mesh and writes its layer on the host. Unity protects omitted objects and leaves the old overlay visible. Keep ordinary omission protection. A saved paired inventory126 may carry uvOnlyDecals as an optional array of decimal ID strings disjoint from objects. Only include confirmed local projected IDs from DecalBase.layers when the projector is enabled, visible and has no mesh or pending fallback. Never create a Unity object from the array. Mark actual wrapped object rows with wrappedDecal true and persist the marker on the existing linked Unity object. For a fresh accepted inventory, hide only a known wrapped renderer with matching ownership in this pairing, respecting local edits, replacement, unlink and deletion. Use RendererHiddenByLink to restore through normal mesh rows. Never delete objects or assets. Unknown legacy objects remain protected. Test reversion, virgin UV, explicit vs ordinary omission, invalid or stale IDs and fallback behavior.
## Ownership
| Role | Files |
| --- | --- |
| Hub | src/editor/livelink.cpp, src/editor/artist126/syncsender/a126_syncsender.h, docs/decisions/0254-decal-inventory.md, this task, changelog.d/1679-conversion.md, builds |
| Unity implementer | bridges/unity/com.blendity.livelink/Editor/LiveLinkProject.cs, Editor/LiveLinkApplier.cs, Runtime/BlendityLink.cs and Tests/Editor/ProjectSyncTests.cs |
| Test engineer | tests/test_link_history_session.cpp after implementation |
| Reviewer | Read only |
Use on-save snapshots only. Keep optional fields backward compatible. Other ongoing files are disjoint.


## Evidence
The new paired-session tests caught a missed first inventory and an extra inventory on settlement. Link::tick seeds the first saved membership before sync. The revised Windows sender passed 194 checks on each flavor. Unity 2022.3.22f1 passed all ten DecalConversion1679 cases in local-build/verification/audit1650/unity1679.xml. Independent review added the requirement to protect MaterialPropertyBlock overrides. Editor/LiveLinkRecovery.cs shares an inventory-local ownership index for multiple converted IDs. No duration was measured.
