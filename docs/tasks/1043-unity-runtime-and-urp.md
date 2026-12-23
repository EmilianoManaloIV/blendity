# 1043: Unity runtime and URP

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Implement player-safe group occupancy, UnityEvent hooks, local audio and optional URP profile weights. Keep built-in builds free of mandatory URP references.

## Scope

Own Unity runtime and URP within Transfer and engines. Start inputs from 1011, 1012. Additional acceptance inputs from 1015, 1018, 1019. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- bridges/unity/com.blendity.livelink/Runtime/
- bridges/unity/com.blendity.livelink/Tests/Runtime/
- tests/vg124/test_1043.cpp
- docs/tasks/1043-unity-runtime-and-urp.md
- changelog.d/1043-unity-runtime-and-urp.md

## Acceptance criteria

1. Compare actor traces with shared fixtures. Trigger subsets work, baseline volumes return, local callbacks survive reload and standalone players run without editor code.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Transfer and engines acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Runtime contract and focused tests

1042 calls BlendityVolumeGroup.Configure with selected colliders and resolved effect metadata, and Retire on reset. Keep generated state separate from inspector-owned serializable bindings. Use one relay per generated trigger object. Reduce complete contact pairs by Rigidbody root at the next fixed step. Test duplicate and compound contacts, same-step seam, second actor, final exit, disabled trigger cancellation, refresh suppression and preserved UnityEvent objects. Match v1 local keys and purposes explicitly. Sample a locally assigned listener and camera independently. Test shared AudioSource and optional rendering Volume weight priority, fade and restoration on retirement, including adjacent box seam. Keep optional pipeline integration player-safe. Compile C# against installed Unity managed references in isolated scratch, reserve actual engine runs for Hub. Independent test and review follow implementation.

## Implementation and verification

Unity 2022.3 runtime assembly. Each generated trigger GameObject must have one collider. The group reduces active relay contacts at FixedUpdate, with the attached Rigidbody GameObject as actor or the collider GameObject otherwise. The actor layer must pass the mask. Refresh discards previous occupancy and suppresses callbacks through the first new physics snapshot. Retirement releases scalar overrides immediately and preserves local settings. Disable and retirement report cancellation once to local cleanup listeners. On reconnect, the relay checks cached pairs with Physics.ComputePenetration to discard stale overlaps without dropping sleeping actors from other groups.

In the Inspector, add a binding with an exact nonempty local key and matching v1 purpose. Assign GameObject UnityEvents for gameplay purposes. For audio assign an AudioListener on the group and an AudioSource on the binding. For post_processing assign a Camera on the group and a local rendering Volume with a profile on the binding. Value sets the target level or weight. Group distance, weight, transition and priority control blending. Use one binding per target in a group. GetBindingStatus(effectId) reports unbound when a request has no key, matching local target or listener. IsOccupied(actor) exposes raw occupancy from the last completed fixed step. Local trigger handlers honor typed enter and exit flags (default on), stay (default off), cooldown in simulation seconds and once_per_visit. Checkpoint handlers support once_per_session. These limits apply per actor and local binding. Cancel is for cleanup only. Use the concrete BlendityActorEvent.AddListener and RemoveListener methods for runtime registration so the binding can track listeners. The 1042 adapter supplies the typed fields. Other fieldsJson tuning remains metadata.

VolumeDepth follows 1018 exposed-face subtraction for unrotated boxes. Other box orientations, spheres and capsules use individual depths. Convex meshes use containment with temporal transition only. The optional rendering path accesses the fixed public weight field and does not install a pipeline or create assets.

VolumeGroupTests uses the 1009 lobby fixture positions, weights and event frames. Play Mode, standalone builds, scene reload and joined 1042 checks await coordinated verification. No geometry stress section applies.
