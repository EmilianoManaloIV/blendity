## 2026-12-03 (round 669): Coalesce heavy automatic overlap checks after edits

**Asked:** Reduce repeat-edit redraw stalls on two-core systems while preserving exact overlap feedback and explicit tools.

**Changed (task 0669, ADR 0162)**

- Give an automatic heavy overlap check a short quiet interval after topology changes. Keep the latest geometry request and reject stale worker results. Count, Select, and Merge still wait for current results when invoked.

**Checked:** In the two-core 5,000-face paired trace, repeat-redraw p95 fell from 62.88 to 30.93 ms and the publication frame fell from 8.95 to 7.78 ms. The candidate added about 49 ms to isolated feedback when the previous worker had already drained. The saved mesh blocks matched. A separate warmed Redo reused its result without launching or recomputing an overlap check. Focused exact-pair checks passed on both Windows build variants and WSL. The paired quick editor stress runs reported zero crashes, stale pictures, or changes missed by the counter over 1,500 fuzzed frames each.

<!-- README -->
after: **sculpt** with brushes, DynaMesh and Dyntopo.
On two-core systems, heavy automatic overlap checks after large edits wait briefly for the geometry to settle (round 669).

<!-- docs/USABILITY.md -->
after: | Only text and number fields could take the keyboard:
| A previous automatic overlap worker could compete with the next dense edit on a two-core system. (round 669) | Heavy automatic checks coalesce after changes. Count, Select, and Merge still use the exact current geometry when invoked. |

<!-- docs/PERFORMANCE.md -->
append:
## Round 669: automatic overlap checks on two cores

On the pinned WSL fixture with 5,000 selected faces, 8 GiB and zero swap, repeat-redraw p95 fell from 62.88 to 30.93 ms across both executable orders. The candidate deferred fresh automatic work until a quiet interval and eliminated previous-worker overlap with the measured repeat. The isolated idle control showed the added feedback cost. See [task 0669](tasks/0669-overlap-edit-tail.md) for the matched redraw, readiness, and completion measurements.
