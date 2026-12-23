# 1127: Replay and compatibility laboratory

- **Status:** approved for dispatch
- **Authorization:** owner 1.2.5 plan, Hub brief 1127
- **Requirements:** R-06 binary interchange, Q-03 automated checks, Q-06 interrupted transfer. R-01/R-07 UI, Q-04 frame time and Q-05 undo remain joined checks.
- **Decisions:** ADR 0055, 0183, 0123, 0134 and pending 0211
- **Implementation:** task owner
- **PR:** Hub integration

## Goal
Give bridge testers reproducible old/new sessions and identify the first divergence when delivery breaks.

## Scope
CPU fixture generation, capture comparison and replay. Hub owns actual editor pairs, project persistence and performance.

## Likely files
- tools/ll125/replay/
- changelog.d/1127-replay-and-compatibility-laboratory.md

## Acceptance criteria
1. Both mixed directions and legacy pairs carry the original subset. Only mutually capable peers extend it.
2. Uneven reads preserve UTF-8 and binary payloads. Reject damaged or incomplete captures.
3. Interruptions preserve the prior complete state. Duplicate and late pages cannot restore deleted owners. Reconnect accepts a fresh snapshot and preserves local data.

## Tests and checks to run
Run Python unit tests and export fixtures in a fresh temporary directory. Hub runs joined livelink groups, stress and four real bridge pairs against pinned inputs.

## Risks and edge cases
A valid frame may contain corrupted bytes. Compare against known-good captures. Model results cannot qualify engine dispatch or persistence.

## Documentation to update
Include CLI and scope in the tool README and changelog fragment.

## Outcome
On 439a18a3, py -3 -B tools/ll125/replay/test_lab.py passed six CPU tests.
Independent testing found stale binding reuse after owner ID recycling. Retiring
seen tokens passed independent retest and read-only review. Hub still needs
real negotiated pairs, local override persistence, editor and CI evidence.

## Joined Godot readback (j1127)
Approved by Hub on 0a5b077c5. Add tools/ll125/live/readback/godot* and
a scratch-only callsite patch for the j1130 campaign. Read actual applied
Godot nodes at each of five checkpoints. Separate survivor and deletion
target, record native mesh, UV2, material, light, camera, group, session,
time, observation order and unmanaged control. Preserve original probe fields.
Coordinate canonical comparison with j1124. Never infer missing receiver
measurements from stage or sender data. Test patch application and failure
paths with CPU scripts. Hub owns execution, normalization and verify.py.
