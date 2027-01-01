# 1673 Wrapped decal visibility on saved Unity scenes
- **Status:** in review
- **Authorization:** Owner requested local decal stress, UI and VRChat fixes. No PR.
## Reproduction
Mouse1673, UVFloor1660 to UVFloor1661. Save both marks hidden. The floor reverted, the dome still showed the graphic and Unity retained one omitted object.
## Acceptance
Send an explicit renderer state for a hidden or disabled mesh-backed decal. Preserve authored activation, identity, children, mesh and omission safety. Re-enable on show. Keep meshless UV projectors off the wire. Verify initial snapshot and save-only changes, including silence before save, via paired session. Exercise gallery through Unity and local SDK. Existing object renderMesh contract (LiveLinkApplier.cs OnObject), no schema change.
## Ownership
| Role | Files |
| --- | --- |
| Hub | src/editor/livelink.cpp, this spec, changelog.d/1673-visibility.md, scratch builds and desktop |
| Test engineer | tests/test_link_history_session.cpp |
| Reviewer | Read only after tests |
Independent receiver audits are read-only. Windows Full and Lite, Linux targeted groups. Retain 1672 UI coverage.
Review follow-up. Object-only clients temporarily detach direct children in world coordinates while a decal is hidden. Unity retains the authored parent. Test both routes including world placement and reattachment.
Additional owner scope. Include ordinary MeshRenderer enablement on Unity via renderMesh without changing object, child, collider or underlying geometry. Exercise opposite parent/child edits while hidden to guard against local transform leakage.
## Verification
Paired sessions in tests/test_link_history_session.cpp passed on Full and Lite (402 checks per flavor) and Linux (1,607 including harness). Object-only receivers detach direct children in world space and restore them when visible. An equal and opposite parent/child movement is covered. Unity kept the child attached. Review approved after these corrections. See local-build/verification/audit1650/*-1673-1676.log and linux1673-combined.log.
On the desktop the isolated UVFloor1660 scene fed UVFloor1661. Reconnecting with both graphics hidden removed the stale image. File > Save restored the UV floor independently, then the dome. Hiding the dome again left eight objects, zero omissions. The Unity SDK local Windows Build & Test showed zero alerts, clean brick and the floor graphic at spawn. No upload or traversal claim. In a second pass toggling the ordinary Plane MeshRenderer hid and restored the floor. Saved gallery1673.py checks before and after confirmed object 497465853, GUID 4a5adc6660d5d9247b922f32b98930e1, 114 vertices and the 2048 floor. Native display of detached children outside Unity and switching a visible wrap to UV are separate checks.
