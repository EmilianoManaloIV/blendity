# 0923: Avoid copying historical Console lines on editor startup

- **Status:** in review
- **Authorization:** 1.2.2 tasks 0883, 0908, 0909
- **Requirements:** R-01, Q-03, Q-04, Q-06
- **Decisions:** ADR 0123 and ADR 0134
- **PR:** #549

## Scope and acceptance

Keep the complete process log. When a new editor takes its first frame, keep the last message for the status bar and defer copying previous messages until the Console log is shown. Preserve frame ordering, collapse, filters, warnings and fixes. Avoid temporary copies in the idle check. Handle clear and replacement between frames even when the count is unchanged. Do not truncate, suppress, clear or change the log format.

Measure copies on new editors after a long history and check fresh startup. Compare the same connected workflow before and after. Verify generation changes, history restoration, current warnings and that old warnings never replay. Require independent review and regression tests. Keep the two-hour endurance result separate.

## Outcome

The first poll reads the status line and records how many preceding entries belong to the same log generation. The Console restores those entries on demand. The idle loop checks generation and count without copying text. A clear invalidates the previous cursor and any old Fix, even if the new log has the same size.

Independent review caught the possibility of a stale Fix after Clear. The first correction bound each remedy to an exact entry. In round 506, a second editor repeating a warning then removed the first editor's Fix when the messages collapsed. The paired views differed on 12 of 118 frames. Matching the latest local refusal for that warning within the same generation and poll restored parity on all 118 frames. Follow-up review passed. Tests exercise restoration, a warning written after the poll, duplicate warnings and simulated stale generations without clearing other tests' history.

After the correction, Windows release tests used clean full and dependency-free builds with the two changed translation units recompiled and relinked. Editor and HCI passed with 5,684 and 3,293 checks on full, 5,656 and 3,290 on reduced. Incremental dependency-free Linux passed 5,675 and 3,289. The 17 new checks passed in all three builds and under Linux ASan and UBSan with leak detection disabled. The sanitizer run also passed the focused Console actions, toast and joined editor checks. See the [storage comparison](../perf/0910-results.md#console-history-on-first-frame).
