# 1416: Verify the complete saved Unreal wall after refresh

- **Status:** in review
- **Authorization:** Hub assignment for #555, audit1411 finding 3
- **Requirements:** Q-03
- **Decisions:** none
- **Implementation:** wall1416 on 925895597
- **PR:** [#555](https://github.com/EmilianoManaloIV/blendity/pull/555)

## Scope and goal

Strengthen the disposable Unreal wall producer and journal readers only.
Coordinate shared probe files with 1415. Preserve all other gates, especially
offline PID, map digest and transport. No production changes, native runs,
builds, project access, publication or sealed-stage edits.

## Acceptance

1. Require one stable saved actor and root mesh component, registered
   collision, transform and manual box identity. Verify a nonzero hex GUID,
   local geometry and attachment through reconnect, refresh and offline.
2. Check all 66 saved box IDs, dimensions, orientations and positions at
   each checkpoint against sender.cpp. Only 1,12,23,34,45,56 move left
   25 cm at refresh. Reject missing, duplicate or extra shapes.
3. Require exact successful copy and refresh action messages, wall asset
   identity, revision 1 then 3, saved metadata and durable mesh package
   bytes through reconnect and offline. Verify separately from the map.
   Reject missing and contradictory raw evidence, including generic action
   errors. Preserve incomplete probe output as diagnostic gaps.
4. Run positive and negative CPU controls, existing probe and journal
   regressions, independent test then review. Document native limitations.

## Evidence

Independent CPU tests cover every box at four checkpoints, identities,
metadata, offline transport contradictions, action failures and map and mesh digest rejection. Run
py -3 -B tests/test_wall1416.py, tests/test_unreal_volumes1383.py,
tests/test_unreal_listeners1405.py and the volume journal suites.
The joined probe needs a fresh Unreal build, live run and offline reopen.
Keep both archived .uasset files and the .umap plus all four native
sidecars. Older captures lack these fields and cannot qualify. No production
geometry stress path changed.
