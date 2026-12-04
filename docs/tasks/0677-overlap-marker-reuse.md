# 0677: Reuse exact overlap markers on a stable viewport

- **Status:** in review
- **Authorization:** The owner approved task 0677 and ADR 0163 in the Blendity Hub on 2026-12-03.
- **Requirements:** R-05, R-07, Q-07.
- **Decisions:** ADR 0163, with overlap detection and worker scheduling governed by ADRs 0040 and 0162.
- **Implementation:** Editor implementer, independent test engineer and code reviewer. The Hub owns the shared timing window and publication.
- **PR:** Pending. Targets main.

## Goal

Reduce frame work while the edited mesh, its overlap result and its view are stable. Keep the same rings and lines over the same Scene pixels.

## Scope

- In: Measure the recurring overlap draw on a warmed Scene, then test reuse of the exact composited marker pixels when both projection inputs and the underlay match.
- Out: Changes to overlap detection, scheduling, Count, Select, Merge, point or edge caps, marker colors, quality or other overlays.

## Likely files

- `src/editor/zfight.cpp` for marker draw and cache lifetime.
- `src/editor/editor.h`, `src/editor/editor.cpp` and `src/editor/editor_commands.cpp` for private state, frame cleanup and profiling.
- `src/render/canvas.h` for read-only access to the stroke state that gates safe reuse.
- `tests/test_modeling.cpp`, `docs/decisions/0163-overlap-marker-underlay-cache.md` and `changelog.d/0677-overlap-marker-reuse.md`.

## Acceptance criteria

1. Compare complete Scene Canvas ARGB words, including alpha and an exterior sentinel, with the existing marker draw at a fixed warmed view. Include coincident rings, antialiased edges, a nontrivial background and a force-fresh control. Keep overlap pairs, mesh, depth and IDs exact.
2. Revalidate after camera, transform, mesh, result, clip, rectangle or DPI changes, Scene reopen, Hide Overlaps, and Undo/Redo. A changed earlier overlay beneath a cached marker must produce the new composited frame immediately. Count actual hits and fallbacks, and verify hidden or pending markers leave the Canvas unchanged.
3. Compare paired on-screen, off-screen and hidden controls on two distinct cores with an 8 GiB ceiling and zero swap. Report p95, p99, most expensive frame, fallback frequency, and incremental memory. Require repeatable warmed savings and no repeated small/offscreen regression. Preserve exact output with a bounded footprint and ordinary draw when the cache is ineligible.

## Tests and checks to run

- Reuse the current exact overlap and Scene cache regressions, then run the modeling and editor groups on both Windows variants and Linux.
- Compare exact controlled color captures and paired quick editor stress before the hosted suite. Record zero fresh Scene raster calls during warmed timing.

## Risks and edge cases

- Earlier UI layers can change while the Scene render stays cached. Validate their actual pixels before reusing a composited patch.
- Reordering, merging or deduplicating antialiased marker strokes can change byte-level output.
- Bound the patch by all potentially written pixels. Include a marker pixel that initially has the same value as the underlay, then change that underlying pixel and verify it is repainted.
- Caches may retain stale references across mesh replacement and Undo. Retain pixels and stable identities with a bounded lifetime.

## Documentation to update

- Record pixel equality, work and memory bounds, fallback cost and independent review. Add the task fragment and its performance fold entry. Record the approved cache decision in ADR 0163.

## Outcome

One stock PR #522 pilot ran 16 cached frames per state on the warmed 1,000-face fixture. In the framed view, editor work p50 rose from 0.8 to 7.2 ms and p95 from 1.05 to 7.75 ms when markers were shown. Off-screen p50 moved from 0.7 to 1.2 ms. Camera warmups had a fresh Scene render and the measured rows had zero. The framed crop changed where the markers were painted, and the off-screen crop and upper control strip matched exactly. This ordered pilot identifies marker draw as a budget-sized cost. The later four fresh processes reversed both camera and Show order and reproduced the cost. In pooled samples, on-screen frame p50 was 0.55 ms hidden and 6.50 ms visible, p95 was 0.80 and 7.29 ms, and p99 was 1.00 and 7.80 ms. Off-screen p50 was 0.50 and 1.10 ms. All 256 measured frames had zero fresh Scene renders. Each framed crop changed 13,316 pixels, all off-screen crops and upper control strips matched, and overlap pair counts and saved mesh hashes were identical across the trials. Scratch receipts are `0677-overlap-overlay/blendity-0677-overlay.oZd5asAw/result.json` and `0677-overlap-overlay/pilot-rechecked.json`. [Marker draw](../../src/editor/zfight.cpp) · [Scene overlay order](../../src/editor/scene_view.cpp)

Independent review checked the antialiased write bounds, exact before-patch comparison, 8 MiB pixel payload limit and frame cleanup. The first optional-library Windows pass verified the full ARGB replay and changed-underlay case. A separate edit fixture initially expected a single extrusion to change coincident markers and an uncommitted object transform to survive Undo. The corrected fixture commits the transform, extrudes three coincident faces and tests camera and DPI separately. Both focused cases then passed all 89 assertions on the optional-library MSVC 14.51 build. The final platform and paired timing results follow.

The same Windows build passed 35,458 modeling checks. A separate headless editor journey recorded cache hits in all 16 framed Scene samples. The marker memory account held 248.2 KB, dropped to zero after closing the Scene tab, returned to 248.2 KB after reopening it, and dropped to zero after Hide Overlaps. This was a functional check while other work ran. Evidence is in scratch `0677-overlay-pair/native-lifecycle-bb34822b/result.json`.

All three normal builds passed 89 focused checks. The modeling and editor groups passed 35,458 and 4,489 checks on Windows with optional libraries, 33,135 and 4,469 on dependency-free Windows, and 33,135 and 4,447 on Linux. The real Scene lifecycle check also passed on Linux.

The quiet Linux run used two distinct cores, an 8 GiB ceiling and zero swap. Each executable order measured 64 warmed frames per state. All measured rows reused the Scene raster. Saved mesh blocks, topology, pair counts and Scene crop RGB hashes matched. The focused tests also compared Canvas alpha, depth and picking.

| Visible case | Frame p95, stock to candidate, in both orders | Frame p99, stock to candidate, in both orders |
| --- | --- | --- |
| 1,000 faces, framed | 11.29 to 1.10 ms and 8.39 to 1.19 ms | 14.72 to 3.10 ms and 8.97 to 4.22 ms |
| 100 faces, framed | 2.29 to 0.80 ms and 2.00 to 0.89 ms | 2.40 to 0.90 ms and 2.17 to 1.00 ms |
| 1,000 faces, offscreen | 1.89 to 1.59 ms and 1.80 to 0.99 ms | See raw summary |
| 100 faces, offscreen | 0.90 to 0.70 ms in both orders | See raw summary |

In the framed 1,000-face case, the worst samples fell from 15.6 to 6.5 ms and from 9.1 to 7.5 ms. Each candidate visible series had 64 hits and no fallbacks. The comparison and copy each cost at most 0.02 ms in those samples. The framed hidden control had p95 increases of 0.22 and 0.10 ms in the dense fixture. The small hidden control was equal in one order and 0.19 ms higher in the other. Entire-process peak changes ranged from about 1.35 MiB lower to 0.33 MiB higher. The functional lifecycle check isolates retained marker storage from that process-wide variation. Evidence is in scratch `0677-overlay-pair/verified-a/summary.json` and `0677-overlay-pair/wsl-normal-lifecycle.json`. The combined stack results follow.

The separate native Windows comparison matched saved mesh blocks, topology, pair counts and all four Scene crop RGB hashes for each of the 100- and 1,000-face fixtures. Each framed candidate recorded 16 hits. This is a functional comparison. Evidence is in scratch 0677-overlay-pair/native-parity-0a21d8a3/result.json.

The combined builds on top of PR #525 passed 62 material, 16 Unity, 346 CPU shadow and 89 overlap-marker checks in each configuration. Windows with optional libraries passed 3,706 asset, 35,458 modeling and 4,485 editor checks. Dependency-free Windows passed 3,663 asset, 33,135 modeling and 4,468 editor checks. Linux passed 3,668 asset, 33,135 modeling and 4,447 editor checks. The editor ran the same 361 named tests as the #525 parent in each configuration. An independent manifest comparison matched all 1,023 executable input entries against the combined test worktree and confirmed both pre-existing CPU shadow declarations in the shared header. Paired Linux editor stress ran 1,500 fuzzed frames and 2,674 events in each build with zero crashes, stale pictures or missed changes. The stress runs are correctness evidence. See scratch `0677-overlay-pair/combined-linux/paired-stress`.
