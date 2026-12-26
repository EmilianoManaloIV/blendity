# 0212: Persistent Live Link binding ownership

- **Status:** accepted under the approved 1.2.5 plan
- **Date:** 2026-12-22
- **Requirements:** R-06, R-11, Q-03 through Q-06

## Context
ADR 0178 requires ownership evidence before native updates. ADR 0183 binds lighting by geometry and object. Identical names and shared meshes distinguish neither placement nor local edits.

## Decision
The producer assigns persistent case-sensitive tokens before export. Scene is project-qualified, unique across projects, stable on reopen and fresh on independent copy. Use 1–128 ASCII letters, digits, underscore or hyphen for scene (ADR 0211), 1–128 for other tokens. Persist source, placement and submesh IDs across edits and slot reorder. Duplicate placements get fresh instance IDs. Use a stable singleton submesh token for unsplit objects. Never recycle IDs or infer from display names, hierarchy, connection or addresses.

Binding v1/scene/source/instance/submesh points to v1/scene/asset/id. Asset IDs include the resource kind in their allocation domain. Keys are opaque, never filesystem paths. Relinking changes the asset reference. Each destination keeps one IdentityStore per scene and trusted owner. The receiver verifies actual project and native ownership separately. It alone sets the override token referencing its local edits. Reject mismatches, stale revisions and conflicting repeats. A deletion retains the asset reference and override. A newer explicit restore can reactivate it. Revisions are positive uint64 per binding and survive reconnect and Undo.

## Consequences
Keep deletion history until retiring the store. Save deterministic local snapshots outside the frame loop, commit alongside native state, and load into a fresh store before accepting updates. The checksum catches accidental damage and provides no authority. Legacy peers retain ADR 0055 behavior. Producer ID persistence, native transactions, negotiated transport and project migration belong to integrations.
