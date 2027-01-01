# 1460: Define mesh and placement identity

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task C2 for local implementation
- **Requirements:** Q-03, 1.2.7 Live Link shared mesh and instance brief
- **Decisions:** ADR 0212, ADR 0221
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Keep each component of a placed object addressable when two placements share a mesh. Distinguish the base mesh and its levels of detail across reconnects.

## Scope
- Derive local keys from trusted scope and persisted 1.2.6 targets. Reuse the existing placement registry.
- The Hub owns build and test registration. Producers own token persistence and revision checks. No transport, file format, project data or deployment changes.

## Likely files
- C2 owns src/scene/link_identity.h and .cpp (keys), tests/test_link_identity.cpp (tests_link_identity), this spec and the matching fragment. The approved plan assigns consumers separate prefixes.

## Acceptance criteria
1. Rename preserves object and component routing. Duplicate uses a fresh object with the same mesh. Reconnecting with persisted IDs reproduces both bindings and prevents ID reuse.
2. Project, branch and scene isolate all keys. Component and mesh can change independently. Level zero and each valid higher level have separate binding and resource keys.
3. Reject foreign scope, missing or malformed tokens and invalid levels without changing data. Preserve existing route and asset keys.

## Tests and checks to run
- Run BLENDITY_TEST_FILTER="C2 Live Link", identity and editor groups on Windows and Linux in Hub slots with scratch project and trash. Check the fragment locally.
- No geometry or timed work, so no stress section applies.

## Risks and edge cases
Names, paths and connection IDs cannot identify an object. A producer must supply a persistent kind-qualified mesh token and a trusted scope. Reject an absent asset even though generic targets can represent deletion.

## Documentation to update
changelog.d/1460-c2-define-mesh-and-placement-identity.md including the architecture row.

## Outcome
Implemented link_identity::keys using artist126::identity::route_key and asset_key.
tests_link_identity traces Scene::duplicate, save_scene_text, load_scene_text and
PlacementIds::load with a producer-supplied fixture mesh token. The test does not
establish producer persistence of the token or native engine ownership.
Local py tools/dev/changelog.py check passed. Hub registration, Windows and Linux
test execution, independent testing and review remain pending under HUB.md.
