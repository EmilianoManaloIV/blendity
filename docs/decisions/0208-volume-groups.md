# 0208: Scene-local Volume Groups

- **Status:** accepted under the approved 1.2.4 plan
- **Date:** 2026-12-23
- **Requirements:** R-01, R-07, Q-01, Q-03 through Q-05
- **Scope:** task 1008, preserving ADRs 0196 and 0202 through 0204

## Context

A baked building can contain several rooms. A room may contribute to both an interior effect and a smaller alarm zone. Copying the collision geometry for each use would make edits diverge. Labels and vector indices change during ordinary editing.

## Decision

Keep an independent Model in each scene. Groups and members have separate nonzero unsigned 64-bit ID spaces. Persist IDs as canonical decimal strings. Preserve IDs across rename, reordering and reload. Allocate fresh identities for new records and remap references together on duplication. Never recycle a dangling identity for an unrelated record.

A group lists unique member IDs and ordered, unique profile keys. A key resolves by decimal Profile.id in the separate catalog. Retain unresolved keys. The label, overlay color and edit lock have no bearing on occupancy. Disabling a member affects every group referencing it. Disabling one group leaves others intact.

Each member identifies an owner. TriggerPart selects one nonzero part ID. AllTriggers explicitly selects only trigger parts. Both require existing eligible collision data. Box and Convex use owner-local geometry with a local affine transform, box half extents or convex hull points. Only TriggerPart carries a nonzero part. No shape implies a physics creation request. Keep source revision (zero if unknown) and provenance for revalidation.

For example, member 31 refers to trigger part 6 of owner 4 at revision 42. Group 12, Mansion Interior, lists members 31 and 32 and profile key "7". Group 13, Alarm, lists member 31 and profile key "8". Unloading owner 4 leaves both references to 31 intact.

Point samples identify a logical actor root, camera or listener, world position and layer index. Events identify group, logical target and step. Cancel distinguishes teardown from departure. Restore and preview must suppress one-shot actions.

## Consequences

An old scene starts with an empty model. The model neither embeds nor writes cc1 or cc2. Structural validation checks identity, finite data and field ranges without resolving references. Before use, consumers must check availability, trigger status, revisions, invertibility and hull volume. A partial load or stale source must never expand selection. Lookup helpers scan vectors for occasional use. Runtime queries need their own index.
