# 0885: panels and lists

- **Status:** in review
- **Authorization:** owner-approved [1.2.2 plan](https://chatgpt.com/space/page_27e06990b5b48191aa5a8fca51abd6e2) and explicit instruction to implement all 32 tasks
- **Requirements:** R-01, Q-03, Q-04, Q-06
- **Decisions:** ADR 0123 and ADR 0134
- **Implementation:** Interface owner with independent verification
- **PR:** pending Hub integration

## Goal
Profile repeated filters and layout in panels.cpp, project_window.cpp and ui.cpp. Count rows visited and avoid rebuilding unchanged Inspector, Hierarchy and asset lists. Retain existing list virtualization.

## Scope
Use the [integration index](../perf/0880-index.md) for single-writer ownership. Integration inputs are 0881. Preserve existing file formats and user settings. Exclude paused reviews and unrelated feature changes.

## Likely files
- `src/editor/panels.cpp`
- `src/editor/project_window.cpp`
- `src/editor/ui.cpp`

## Acceptance criteria
1. Test rapid searches, rename, multi-select, keyboard focus, high DPI and split views. Repeat 0863 at all twelve settings. Changed content redraws immediately and idle panels reuse valid results.
2. Retain reproducible evidence and report skipped paths separately. Verify equivalent results before claiming any speedup.

## Tests and checks to run
Run the focused 0885 cases, then hci,editor and editor checks on both Windows configurations and Linux. Repeat affected stress workloads on the comparison and joined builds. Verify Undo, invalidation and cancellation where applicable.

## Risks and edge cases
A delayed result can outlive its scene. Exercise rapid changes, removal and reopen. Check that reduced configurations expose missing capabilities.

## Documentation to update
- `changelog.d/0885-panels.md` and this task outcome.

## Outcome
Candidate awaiting independent verification. Source inspection found that Project filtered the full listing, joined every matching path, then tested every row against the clip on every draw. The candidate retains indices and paths until a listing refresh, folder change or search change. Selection still sees the full filtered order. The Inspector reuses up to 1024 exact label decisions per query while reflection, input and geometry remain live. The Hierarchy already caches flattened rows and clips drawing. Its redundant second query conversion was removed.

For a cold and repeated draw, inspect `ui::Context::panel_visits` after each frame. Compare Project scanned entries and drawn rows, Inspector queries checked and recomputed, Hierarchy name checks, rows built and rows drawn. Hierarchy name checks include both key hashing and filtering. A no-match search over N objects counts N checks with caching disabled and 2N on a cold cached draw. A periodic folder refresh deliberately rescans. Check retained path memory on a large folder. No latency or memory improvement has been measured.

An independent arithmetic comparison matched the previous inclusive clip rule for 960,000 row cases using the dimensions in the new HCI test. This checks the formula only. Added HCI tests for filtering, rename, removal, range selection and scaled clipping. Builds, runtime tests, keyboard focus, Undo, split views, reopen, the twelve-setting sweep, paired measurements and joined verification remain pending.

Hub follow-up. Independent review passed. 133 reduced Windows checks passed including Inspector focus, Project rename and Hierarchy name visits. Joined stress and paired measurements remain open.
