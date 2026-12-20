# 0183: Unity Live Link baked lightmaps

- **Status:** accepted
- **Date:** 2026-12-19
- **Requirements:** R-05, R-06, R-11

## Context
Transfer completed Blendity lightmap bakes and their matching renderer UVs to Unity, apply them automatically and persist them under Assets/Blendity Live Link/Lightmaps.

## Decision
Keep existing bridge peers compatible through advertised capability. Persist generated files separately from native Unity bakes and bind by object and geometry identity.
Send linear colour pages once per published page and bind a second, capability-only GLB to each eligible object.
Use the source render triangles for the atlas channel. Retriangulating a mirrored polygon can change a diagonal.
The same object can leave a bake and return to it, so a fresh binding identifies each pending worker completion.
Persist the page, mesh and a geometry signature on the existing scene link. Rebuild the transient Unity
renderer index when the scene opens.

## Consequences
Asynchronous bake and mesh data can arrive out of order. Refuse mismatched data. Keep all Unity asset writes on its editor thread.
Immutable texture files permit sharing and preserve older scenes at the cost of retaining superseded bakes.
Existing directional Unity scenes keep their own lighting. This transfer covers non-directional colour pages only.
