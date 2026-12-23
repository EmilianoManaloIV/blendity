# 1014: Persistence and migration

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Serialize the registry, profiles, membership, exclusions and edit provenance. Implement copy, paste and snapshot remap hooks.

## Scope

Own Persistence and migration within Data and runtime. Start inputs from 1008. Additional acceptance inputs from 1012. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- src/scene/vg124/save.h
- src/scene/vg124/save.cpp
- src/scene/scene_io.cpp
- src/scene/snapshot.cpp
- src/scene/snapshot.h
- tests/vg124/test_1014.cpp
- docs/tasks/1014-persistence-and-migration.md
- changelog.d/1014-persistence-and-migration.md

## Acceptance criteria

1. Open 1.2.3 unchanged. Round-trip duplicate names, Unicode, renamed objects, missing owners, unknown fields, prefab copies and history. Reject corrupt input without partial application.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Data and runtime acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Implementation contract

Use a single optional versioned volume_groups record in scene text, omitted for legacy empty registries. Decode into temporary storage and validate before assignment. Preserve unknown extension records and missing links. Copy the selected owner subset into fresh member and group identities, avoiding unresolved references, and remap profile conflicts and overrides together. Snapshot metadata uses the same payload with explicit source owner IDs. Test empty legacy input, exact Unicode and large-ID round trips, malformed and truncated data, aliases, partial owner maps, profile collisions, and scene history. Hook callers outside reserved files through Hub. Independent test engineer and reviewer follow implementation.

The native record is a whitespace-free vg1 token with counted lists and an end marker. ID and revision fields use decimal integers. Text and opaque extension records use hex bytes. Member provenance stores edit history, including baked piece prefixes. The current model represents exclusions through the explicit member subset, target flags and layer mask. No inferred membership or separate exclusion list is introduced. Unknown catalog parameters and opaque extension records survive scene reload. Future incompatible record versions fail closed.

Snapshot JSON may include a volume_groups string and volume_owner decimal strings on objects. The editor supplies the resolved owner map to apply_snapshot_volumes. Native scene duplication uses the same copy_volumes API. Scene clone and move, the snapshot editor caller and joined runtime verification have separate integration owners.

## Joined snapshot owner review

Preserve path presence separately from the default display name. A volume owner with an explicit path must resolve exactly once within the imported model. A missing explicit path cannot bind by name or create a replacement from its transform. An omitted path requires an unambiguous name, including root and nested objects. Continue supporting new transform-only owners with no path or name match. Keep ordinary snapshot matching unchanged. Test omitted, unique, repeated and missing paths including a namesake at another level and an explicit path with a transform.
