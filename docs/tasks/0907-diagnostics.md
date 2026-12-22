# 0907: explain slow frames

- **Status:** in review
- **Authorization:** owner-approved [1.2.2 plan](https://chatgpt.com/space/page_27e06990b5b48191aa5a8fca51abd6e2) and explicit instruction to implement all 32 tasks
- **Requirements:** Q-04, Q-03, Q-06
- **Decisions:** ADR 0123 and ADR 0134
- **Implementation:** Diagnostics owner with independent verification
- **PR:** pending Hub integration

## Goal
Reuse the existing profiler and counters to separate input, jobs, UI, geometry, draw, uploads and presentation. Add missing low-overhead markers where a concrete question requires them.

## Scope
Use the [integration index](../perf/0880-index.md) for single-writer ownership. Integration inputs are 0881,0882. Preserve existing file formats and user settings. Exclude paused reviews and unrelated feature changes.

## Likely files
- `tools/perf_suite.py`

## Acceptance criteria
1. A recorded slow action points to a reproducible workload and measured phase. Check instrumentation on and off, avoid personal paths and keep results local. New dashboard UI is optional.
2. Retain reproducible evidence and report skipped paths separately. Verify equivalent results before claiming any speedup.

## Tests and checks to run
Verify the tooling deliverable against the inputs above. Exercise the success and failure paths, check links and run the applicable tool tests. Record commands and receipts.

## Risks and edge cases
Stale outputs, mixed revisions, missing work and unmatched hardware can produce misleading results. Treat incomplete evidence as an open check.

## Documentation to update
- `changelog.d/0907-diagnostics.md` and this task outcome.

## Outcome
The Hub also reserved the frame loop, FrameProfile, worst_frame_parts and the round 411 editor test.
To reproduce locally, run the same [world pipeline](../../tools/bench_world.py) in two fresh scratch
copies with separate output folders. Leave BLENDITY_FRAME_PHASES unset for the control and set it
to 1 before launching the second process. Both logs start with `perf mark start`. Run
`py -3 -B tools/perf_suite.py --explain <folder>/pipeline.log` on each. Keep the command, input
manifest, build, device, settings and logs locally with the [0881](0881-measure.md) receipts.
Match the digest and line to the original workload. Only fixed pipeline labels appear in the
report. Other action names are private. Exit 2 means malformed input or no attributable frame.

The [report](../../tools/perf_suite.py) orders actions by longest frame and separates stalls
without frames and marks without phase detail. Ordinary logs show scopes above 5 ms. Detailed
logs use four additional timer reads per frame for event processing and the main-thread
poll block from sculpt remesh through surface evaluation, including settling evaluated steps.
These nest inside UI. Geometry is draw-item gathering and uploads cover mesh transfers.
Scene and Game include nested work. Present includes secondary windows and end-of-frame
housekeeping. Headless runs cannot establish display latency. Never sum nested counters.
These diagnostics cannot verify comparable runs or route coverage on their own. Retain
[0882](0882-coverage.md) coverage checks. No speedup claimed.

From tools, `py -3 -B test_perf_suite.py` and
`py -3 -B -m unittest test_frame_phases test_studio_pairs test_studio_stress` passed (29 unittest
cases, including [offline recordings](../../tools/test_frame_phases.py)). The parser now rejects
malformed start suffixes, truncated elapsed times and mixed ordinary and detailed phase rows.
The Hub reports 12 native checks passed per mode on reduced Windows. Paired recordings,
independent recheck and joined builds remain pending.

After review, the offline parser also refuses incomplete positive-frame actions before or after a detailed row. 30 offline tests passed.
