# 0901: Play stability

- **Status:** in review
- **Authorization:** owner-approved [1.2.2 plan](https://chatgpt.com/space/page_27e06990b5b48191aa5a8fca51abd6e2) and explicit instruction to implement all 32 tasks
- **Requirements:** Q-01, Q-03, Q-04, Q-06
- **Decisions:** ADR 0123 and ADR 0134
- **Implementation:** Physics owner with independent verification
- **PR:** pending Hub integration

## Goal
Profile Jolt bodies at 2,000 and 5,000 objects, compound collision and recovery. Check doorway, straight, L and U stairs, ascent, descent and 60-second impact recovery.

## Scope
Use the [integration index](../perf/0880-index.md) for single-writer ownership. Integration inputs are 0881. Preserve existing file formats and user settings. Exclude paused reviews and unrelated feature changes.

## Likely files
- `src/scene/physics_jolt.cpp`
- `src/scene/colliders.cpp`

## Acceptance criteria
1. Preserve support, joint limits and negative controls. Distinguish a test capsule from built-in controller input. Record unsupported behavior separately. Reduced builds must report skipped Jolt cases.
2. Retain reproducible evidence and report skipped paths separately. Verify equivalent results before claiming any speedup.

## Tests and checks to run
Run the focused 0901 cases, then physics and editor checks on both Windows configurations and Linux. Repeat affected stress workloads on the comparison and joined builds. Verify Undo, invalidation and cancellation where applicable.

## Risks and edge cases
A delayed result can outlive its scene. Exercise rapid changes, removal and reopen. Check that reduced configurations expose missing capabilities.

## Documentation to update
- `changelog.d/0901-physics.md` and this task outcome.

## Outcome
The rigid body setup sampled a mesh even when its explicit Collider already supplied a valid shape. Sampling now happens only for the fallback hull. Play reads each dynamic body's position and rotation together with Jolt's GetPositionAndRotation, preserving world transform and velocity writeback. This removes one BodyInterface call per dynamic body per frame. No speedup has been measured.

Use BLENDITY_TEST_FILTER=0901 with blendity_tests --group physics. The five cases cover a moving mesh hull against an explicit box, 2,000 and 5,000 falling mesh-backed boxes with explicit colliders, doorway clearance and a blocked jamb, 48 independent ballistic capsule hops between adjacent treads in both directions, and a 1,800-frame impact clip at 30 fps plus the unhit control. The recovered clip is reloaded and checked for finite motion, joint limits and residual drift. The stairs exercise landing support. Continuous walking and built-in controller input remain unverified. Reduced builds print a Jolt skip for each case. Recheck the original 0871 and 0876 controls with the full group.

Hub verification pending. Run blendity_stress --only physics --out <scratch> without --quick on both comparison and joined builds. Keep both reports with revision, machine and configuration. Compare the Jolt columns for 2,000 and 5,000 piled boxes over 120 updates. That workload excludes world creation and uses automatic hulls, so it cannot quantify the explicit Collider setup change. Compound and recovery timings need separate collection. No build, runtime, independent review or timing result is claimed here.

Hub follow-up. Independent review passed. Full Windows passed 7368 physics assertions. Joined stress and paired measurements remain open.
