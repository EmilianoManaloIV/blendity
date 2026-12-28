# 1297: Diagnose Blender room surface identity

- **Status:** in review
- **Authorization:** Hub follow-up to task 1284 under approved 1.2.6 plan 097.
- **Requirements:** R-01, R-06, Q-03 through Q-06 as in 1284.
- **Decisions:** Existing material asset naming and ADR 0123. No product changes.
- **Implementation:** Assigned Blender integration worker, then independent testing and review.
- **PR:** Pending Hub integration.

## Goal

Identify why the first Blender capture rejected owner 10 and expose enough native evidence to distinguish sender and receiver problems on retry.

## Scope

Use the pinned win4 sender and isolated trial B records for diagnosis. Correct only substantiated probe assumptions. Exclude builds, native launches and other receivers.

## Likely files

`tools/artist126/hub/room_blender/` checks, probe, focused controls and README.

## Acceptance criteria

1. Compare task 1157 material paths with win4 asset loading, transfer names and the sibling Godot observation. Keep Blender evidence separate.
2. Per Hub steering, leave native rules unchanged. Show sender and native names by owner and active slot. Task 1298 owns fixture filename alignment. Preserve strict UV, pixel, missing-map request, ownership and deletion checks.
3. On capture rejection expose actual active indices, names, keys and assignments, including failures before a complete report. Never use diagnostics as acceptance.
4. Test bad mappings and diagnostics offline. Hand off the limits and any supported upstream findings.

## Tests and checks to run

Focused Python discovery, syntax, changelog and whitespace checks. Hub owns the next native trial. No product stress workload changes.

## Risks and edge cases

Aliases, suffixes, swapped wall copies, unused slots, partial syncs and disconnects must not hide the causal error.

## Documentation to update

Local trial instructions and `changelog.d/1297-blender-surfaces.md`.

## Outcome

Win4 `816a48338` resets loaded material names to file stems in `src/scene/scene_io.cpp` (2011, 2046). `Link::Impl::send_material` in `src/editor/livelink.cpp` sends that name. In `D:/blab/rooms126/trial-blender-b`, sender0.log names office-ceiling while blender.log rejects owner 10 without recording actual names. The sibling trial-godot-b/0.json records the stems. This supports a fixture mismatch. Blender's actual slots remain unobserved until a fresh joined run with task 1298.

On check4 `7e7949ba9`, a read-only diagnostic rechecked all three Godot reports using `room_godot/check_room.py` and an in-memory copy of room.json with exact stems and no expected office-ceiling map only in phase 0. All nine geometry checks passed with optional UV2. Full verification still fails on the empty binding in 1.json. No surface recorded UV2. This cannot qualify a native run.

Windows `py -B -m unittest discover -s tools/artist126/hub/room_blender -v` passed 15 controls including partial bindings, separate native and sender values and rejection of renamed or swapped surfaces. See [diagnostics](../../tools/artist126/hub/room_blender/README.md#diagnosing-active-surfaces). Hub native retry and CI pending.
