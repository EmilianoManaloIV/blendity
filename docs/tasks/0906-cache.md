# 0906: assets and cache lifetime

- **Status:** in review
- **Authorization:** owner-approved [1.2.2 plan](https://chatgpt.com/space/page_27e06990b5b48191aa5a8fca51abd6e2) and explicit instruction to implement all 32 tasks
- **Requirements:** Q-04, Q-03, Q-06
- **Decisions:** ADR 0123 and ADR 0134
- **Implementation:** Memory owner with independent verification
- **PR:** pending Hub integration

## Goal
Measure retained memory across project switches, large image sets, undo histories, preview caches and disconnected devices. Separate host working set, private bytes and device allocation. Coordinate with bake and asset owners.

## Scope
Use the [integration index](../perf/0880-index.md) for single-writer ownership. Integration inputs are 0881,0898,0902. Preserve existing file formats and user settings. Exclude paused reviews and unrelated feature changes.

## Likely files
- `src/image/image.cpp`

## Acceptance criteria
1. Record warm plateau and growth over 20 cycles. Preserve active resources, avoid repeated evictions and verify constrained-memory fallback. Propose a global budget only if local fixes leave a measured problem.
2. Retain reproducible evidence and report skipped paths separately. Verify equivalent results before claiming any speedup.

## Tests and checks to run
Run the focused 0906 cases, then assets,render and editor checks on both Windows configurations and Linux. Repeat affected stress workloads on the comparison and joined builds. Verify Undo, invalidation and cancellation where applicable.

## Risks and edge cases
A delayed result can outlive its scene. Exercise rapid changes, removal and reopen. Check that reduced configurations expose missing capabilities.

## Documentation to update
- `changelog.d/0906-cache.md` and this task outcome.

## Outcome
At 840457be a failed decode after a modification-time mismatch returned before replacing or
removing the stale cache entry. The candidate releases only that colour variant if its last-use
counter still matches. A successful concurrent access or replacement wins. Existing material and
Undo references keep their textures. No global budget change.

Run the assets test containing `0906` with the same fixture on the comparison and joined builds.
Each of 20 cycles loads a changed PNG in both colour modes, checks reuse under a one-byte
budget, removes the file and requests each variant again. Compare the warm mip bytes and
post-release cache bytes at cycles 1 and 20 and inspect every intervening row. Working set
and Windows private bytes are process samples. The fixture uses no device. Treat an unavailable
counter or zero working-set reading as missing.

Pending Hub runs and independent verification. No measured improvement claimed. Full project
switches, large image sets, Undo, previews, cancelled bakes and device disconnection still need
separate 20-cycle measurements with 0881, 0898 and 0902, including device allocation where used.

Hub follow-up. Independent review passed. Full Windows passed 229 checks over 20 image replacement cycles. Joined stress and paired measurements remain open.
