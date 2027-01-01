# 1490: Require explicit VRChat components

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task R8 for local implementation
- **Requirements:** Q-03
- **Decisions:** ADR 0100 (existing native components)
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Ordinary sync must leave Unity VRChat setup alone. Apply only the native components the artist selected in Blendity. Keep manual Unity components intact.

## Scope
- In scope for R8 is the behavior below. Dependencies include C1.
- Exclude publication, deployment and unrelated changes.

## Likely files
- `bridges/unity/com.blendity.livelink/Editor/LiveLinkApplier.cs` and `LiveLinkVRChat.cs` for dispatch and SDK writes.
- `bridges/unity/com.blendity.livelink/Tests/Editor/ReplayTests.cs`, `bridges/unity/run_replay_tests.py` and `bridges/unity/SdkCheck/{BlendityVrcChecks.cs,ExplicitAvatar.json,ExplicitWorld.json}` for recorded replays.
- `bridges/unity/README.md` for artist guidance.

## Acceptance criteria
1. With and without the SDK, verify ordinary Unity sync adds no descriptor, pipeline, avatar or bone components. Explicit additions persist and existing user components survive.
2. Preserve existing project data and unaffected behavior.
3. Approved review repair 3. Persist exact SDK references per type and selection order on Runtime/BlendityLink.cs. Repeated explicit frames, reconnect and scene reload must preserve disabled manual bones on the same object. Refuse manual singleton conflicts. Register the regression in bridges/unity/run_replay_tests.py.

## Tests and checks to run
Replay tests/fixtures/livelink_stream.bin before explicit additions and again after them. Check missing types, repeated frames, retained identities and user edits. Run bridges/unity/run_replay_tests.py with stand-ins and without SDK, then run_sdk_tests.py with real avatar and world SDKs under Hub coordination. No geometry stress applies.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1490-r8-require-explicit-vrchat-components.md

## Outcome
Implemented locally on 5e67f8624. Unity ignores inferred avatar and spring frames and uses only explicit native components. The sender already checks for these in `src/editor/livelink.cpp::has_avatar_components`. Install the updated bridge for this behavior.

`py -B -m unittest discover -s tests/artist126/unitygate -p test_replay_gate.py` passed all seven offline result checks. Both explicit fixtures match the recorded IDs, visemes and blink index. `py -B tools/dev/changelog.py check` and `git diff --check` passed. Native Unity replay, SDK validation and independent review remain pending under Hub coordination.

Review repair 3 uses serialized SDK type, ordinal and component references on BlendityLink. Existing untracked singletons, including components made by older bridges, stay untouched. Repeatable selections get separate components. The protocol has no durable IDs for reordering selections of the same type. ReplayTests.ExplicitRequestsPreserveManualSdkComponentsOnTheSameObject covers duplicate requests, reconnect and save/reopen with a changed pull. Native checks await a Hub slot.
