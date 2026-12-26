# 1350: Unreal controller walking in the Northlight probe

- **Status:** in review (approved for dispatch by Hub)
- **Authorization:** Hub assignment for owner-approved 1.2.5 #555 on 52a191a9a
- **Requirements:** Q-03
- **Decisions:** ADR 0055 unchanged
- **Implementation:** walk1350
- **PR:** [#555](https://github.com/EmilianoManaloIV/blendity/pull/555)

## Goal
Diagnose and prevent stationary controller traces. The physical786 guarded
Northlight unreal-track.txt has one position per route over 62 samples.

## Scope
Only the staged HubObserve.cpp probe, focused offline tests and round records.
Keep receiver, scene geometry, path inputs and existing evidence formats intact.

## Acceptance criteria
1. Run native CharacterMovement with real fixed game-world ticks, grounded
   checks and horizontal input only. No position warping or synthetic arrivals.
2. Exercise the same controller on a separate flat surface before stair credit.
   Record actual movement and fail closed on failed setup or control.
3. Use actual received mesh collision, transforms and channel responses.
   Isolate the test character from duplicate Walker 305. Preserve all eight
   ordered walks, original tolerances, tick budget and per-tick feet records.
4. Clean up temporary world and actors. Leave editor support queries unchanged.

## Tests and checks to run
Independent CPU regression checks, fragment and diff validation, then review.
Hub owns fresh UE 5.8 build and physical run, raw flat and stair trace review,
joined checks and publication.

## Risks and edge cases
Editor-only worlds may skip controller simulation. Missing collision or a
blocked path must never earn success. Offline tests cannot prove gameplay.

## Documentation to update
changelog.d/1350-unreal-walk.md

## Evidence
- In the physical786 guarded Northlight unreal-track.txt, each route has 62
  samples and one unique position. The first two nearby targets fit the old
  tolerance without movement. This does not establish a collision failure.
- UE 5.8 Runtime/Engine/Private/Tests/AutomationCommon.cpp, FTestWorldWrapper,
  starts play with a game mode, advances the frame counter on each world tick
  and restores it during teardown. CharacterMovementComponent.cpp checks
  bRunPhysicsWithNoController in TickComponent and PhysWalking.
- BlendityLinkApplier.cpp, Spawn and Rebuild, attach mesh collision to tagged
  static mesh actors. Walker 305 is an empty object in the guarded godot.wire.
  The traversal world copies linked static mesh collision with no ID exclusion.
- MSVC 14.51 /Zs accepted HubObserve.cpp with UE 5.8 headers and the archived
  q786/v module definitions. Engine header warnings remain. This check did
  not link or launch a native project.
- Hub must require unreal-flat.txt route -1 traveling from X=-60 toward
  X=60 cm with PASS, followed by eight complete grounded routes. Preserve
  failed traces and inspect unreal-walks.json and unreal-track.txt together.
- Independent test engineer ran nine checks including archived-stall replay.
  The four source guards failed against the original probe. The capture audit
  rejected the original traces even with arrival claims changed in memory.
  Fresh sandbox.project staging reproduced the new probe bytes. The existing
  test_check.py passed with guarded sources. Run test_unreal_walk.py with
  --capture NORTHLIGHT --stairs STAIRS_TXT on the next fresh native run.
