# 0892: stroke latency

- **Status:** in review
- **Authorization:** owner-approved [1.2.2 plan](https://chatgpt.com/space/page_27e06990b5b48191aa5a8fca51abd6e2) and explicit instruction to implement all 32 tasks
- **Requirements:** R-04, Q-03, Q-04, Q-06
- **Decisions:** ADR 0123 and ADR 0134
- **Implementation:** Paint and sketch owner with independent verification
- **PR:** pending Hub integration

## Goal
Measure first visible dab and final committed texture separately. Cover paint.cpp, paint_layer.cpp, vertex and weight painting and sketch tools. Investigate stale previews and oversized uploads.

## Scope
Use the [integration index](../perf/0880-index.md) for single-writer ownership. Integration inputs are 0882. Preserve existing file formats and user settings. Exclude paused reviews and unrelated feature changes.

## Likely files
- `src/editor/paint.cpp`
- `src/texture/paint_layer.cpp`
- `src/editor/sketch_tool.cpp`

## Acceptance criteria
1. Compare fast strokes, layered alpha, masks, pen input and large canvases. Preserve every dab, final color and weights, cancellation, Undo, export and reopen. Never count a stale preview as completion.
2. Retain reproducible evidence and report skipped paths separately. Verify equivalent results before claiming any speedup.

## Tests and checks to run
Run the focused 0892 cases, then sketch,editor and editor checks on both Windows configurations and Linux. Repeat affected stress workloads on the comparison and joined builds. Verify Undo, invalidation and cancellation where applicable.

## Risks and edge cases
A delayed result can outlive its scene. Exercise rapid changes, removal and reopen. Check that reduced configurations expose missing capabilities.

## Documentation to update
- `changelog.d/0892-paint.md` and this task outcome.

## Outcome
Candidate against 840457be. Ordinary strokes previously cleared colour and coverage snapshots
for every pixel even though only Smudge and Blend read them. Those tools now size the buffers
on demand and copy each marked tile before reading it. A 4096-square ordinary stroke avoids
80 MiB of snapshot initialization. Dilation uses one byte of scratch mask per pixel instead of
two, scans the original written mask directly, then limits later scans to the range reached.
The first pass still scans the whole image. The per-dab row notifications and final stroke
row span remain unchanged. The latter can include gaps between distant dabs and still needs
GPU measurements. No preview generation was skipped.

The previous serial reset marked every texel as already written on dab 255 and could reuse
old Smudge snapshots. Mark 255 now means unused at rollover. Serial zero still drives the
same jitter sequence. Smudge now tracks the last contributing centroid independently of
serial zero and one. A negative initial coordinate means no texel has contributed yet.
The editor test compares two turns with and without 252 stationary lead-in samples,
checking both directions and committed colour and coverage after Undo and replay.
The initial Windows run passed 12 painterly and 10 dilation checks before this review fix.
The revised painterly case awaits a rerun.

The editor painterly brush test adds 255 low-flow dabs and Undo. The render 0892 case checks
masked padding, channel preservation, ties and callback order. A separate JavaScript model
compared 5,000 ordered fill traces with no differences (seed 892, LCG 1664525 and 1013904223
modulo 2^32, widths 1–24, heights 1–20, passes 1–12). This did not execute the C++ tests.

Run `sculpt_paint` on comparison and joined builds with identical instrumentation.
[0918](0918-preview.md) checks paint coverage and the rendered scene under the brush
instead of relying on a texture captured before hover. [0919](0919-paint-mips.md)
covers live texture levels and a worker finishing during a stroke. The headless
scene sample excludes monitor presentation. Release waits up to ten
seconds for a changed, current cache hash and idle surface worker. Missing observations are
reported separately. Vertex Draw, weight Add and Sketch pen input are separate workloads.
Run `editor`, `render`, `sketch` and `modeling` (vertex and weight paint) under the Hub schedule.
Builds, timings, GPU inspection, layered alpha, large canvases, cancellation, export, reopen,
independent review and comparison with 0882 remain pending. No measured speedup claimed.

Hub follow-up. Independent review passed. Full Windows passed 19 brush checks including rollover and 12 padding checks. Joined stress and paired measurements remain open.

### Follow-up from sanitizer replay

The painterly brush case failed only when the scratch path contained a space. The checker applied to all 3,647 texels instead of 2,504. Keep the coverage assertion and use a spaced filename beginning with a digit. Require the optional final scale to be a whole numeric token. Preserve the previous scale when omitted or if the file cannot load. Keep the UI picker working with its existing single path token.
The new checker fixture passed all 24 assertions in full and reduced Windows, reduced Linux and the sanitizer build. The review caught the case-sensitive OFF regression before integration. Consecutive console whitespace remains normalized by split_ws. The picker supplies a single filename.
