# 1206: Unreal scene bridge

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 051 belongs to unreal.
- **Requirements:** R-04, R-06, R-11, Q-03 through Q-06
- **Decisions:** ADRs 0055, 0210, 0211 and 0212. Keep the existing mesh/deform, colliderSet and vg1 wire.
- **Implementation:** unreal worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Update geometry, material sections, UVs and collision on linked actors. Verify local children, deleted actors, generated assets and baked volume cleanup.

## Scope

Plan 051 covers unreal scene bridge. Coordinate with 004 Capability exchange, 005 Revision rules. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`bridges/unreal`, `tests/artist126/unreal`, `stress/artist126/unreal`, `tools/artist126/unreal_checks`. Use only the relevant subset.

## Acceptance criteria

1. Update geometry, material sections, UVs and collision on linked actors. Verify local children, deleted actors, generated assets and baked volume cleanup.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1206-unreal-scene-bridge.md with the relevant guide changes under ADR 0123.

## Outcome

Record the revision, checks, reviewer and outstanding limitations before handoff.

## Unreal verification

Exercise BlendityLinkApplier.cpp and BlendityLinkVolumes.cpp with actor 42, two sections and UV channels, a local child and collider. Check malformed replacement, deletion twice, stale generated parts and replay. Add Private/Tests automation and focused isolated regression checks.

The scene bridge handles legacy numeric owners and GLB/deform frames. It declines frames carrying an untrusted
revision126 header. Capability advertisement and persisted revision state require the negotiated scope and
revision path. Sender-owned bulk handles retire through the existing explicit reference-counted messages.
Saved volume groups use the existing Bake Volumes operation after explicit vg1 retirement.

- `Blendity.LiveLink.SceneBridge` exercises a reconstructed wire frame through Stream and Apply, then reads native sections,
  UV channels, collision, local attachments, and deletion and replay. `Blendity.LiveLink.VolumeBake` and
  `Blendity.LiveLink.Bulk` add removal and binding checks.
- `Private/Tests/BlenditySceneProtocolProbe.cpp` exercises malformed replacement, UV channels, nonfinite deform, valid
  deform and valid empty geometry. Build it with `BlendityLinkProtocol.cpp` and `BLENDITY_SCENE_PROTOCOL_PROBE`.
  Windows MSVC C++17 passed for the standalone fixture.
- Unreal automation, joined Windows and Linux, native rendering, scene reopen and matrix cases remain pending.

Review follow-up added chart invalidation on normal or UV1 changes and complete GLB JSON validation.
Independent test051 MSVC passed 57/57. Standalone Clang probe passed. Independent review051 approved the corrected candidate for Hub integration. Native verification remains open.
