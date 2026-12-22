# 0882: stress coverage

- **Status:** in review
- **Authorization:** owner-approved [1.2.2 plan](https://chatgpt.com/space/page_27e06990b5b48191aa5a8fca51abd6e2) and explicit instruction to implement all 32 tasks
- **Requirements:** Q-03, Q-04, Q-06
- **Decisions:** ADR 0123 and ADR 0134
- **Implementation:** Reliability owner with independent verification
- **PR:** pending Hub integration

## Goal
Own tools/studio_stress.py and inventory. Reconcile the 67 prior sections with the new registry. Investigate Paint Mode and Research not starting, missing UI upload and splat measurements, Smart UV units, denoiser fallback and reduced Linux library gaps.

## Scope
Use the [integration index](../perf/0880-index.md) for single-writer ownership. Integration inputs are 0880. Preserve existing file formats and user settings. Exclude paused reviews and unrelated feature changes.

## Likely files
- `tools/studio_stress.py`
- `tools/studio_inventory.py`
- `tools/test_studio_stress.py`

## Acceptance criteria
1. Each expected route is measured, failed or explicitly unavailable. Rebuild comparable Windows and Linux baselines separately. Do not rank the 606 and 520 unmatched rows as regressions.
2. Retain reproducible evidence and report skipped paths separately. Verify equivalent results before claiming any speedup.

## Tests and checks to run
Verify the tooling deliverable against the inputs above. Exercise the success and failure paths, check links and run the applicable tool tests. Record commands and receipts.

## Risks and edge cases
Stale outputs, mixed revisions, missing work and unmatched hardware can produce misleading results. Treat incomplete evidence as an open check.

## Documentation to update
- `changelog.d/0882-coverage.md` and this task outcome.

## Outcome
The [stress audit](../../tools/studio_stress.py) now records measured, failed and unavailable routes inside successful section receipts. Non-measured routes require review. OIDN fallback is explicit when logged. Silence about OIDN cannot prove it ran. GPU splat rows identify reported device timings only. Native device submission still needs independent verification.

The [cold survey](../../stress/stress_survey.inc) calls Paint without the surface and mesh maps used by the stroke fixture. Its failed start remains visible and contributes no duration. The [editor](../../src/editor/editor.cpp) redirects the retired Research window to Learn. A Research rectangle is unavailable by design. Smart UV Project uses its own four cells and milliseconds under the wider LSCM header. CSV agreement is still mandatory.

### Reproduction
- Run `py -3 -B -m unittest discover -s tools -p "test_studio*.py"` from the project root. All 30 tests passed, including synthetic missing measurements, reduced library results, paired receipts and stale evidence. In paired audits each valid baseline timing requires a finite, nonnegative candidate value. `test_paired_audit_requires_every_measured_baseline_cell` reproduced the false pass before the fix for `-`, `NaN` and `-1` after a valid first timing. All three now mark the section incomplete and zero remains valid.
- `test_paired_workloads_validate_complete_timing_cells` reproduced ten false passes from numeric prefixes. The audit validates all parts of GPU timings and LiveLink mean/most pairs, including refusal of missing components and `1e309`. It preserves the [LiveLink single-statistic rows](../../stress/stress_main.cpp#L5984) and separate memory formats. Ranking still uses the first reported value. Offline replays after this repair retained the Windows and Linux counts below with exit 2 on both.
- Independent Linux replay by test0882 in WSL with `python3 -B tools/studio_stress.py "$HOME/studio-stress-4489" audit stress/results/baseline.md` validated all 67 archived receipts with no incomplete sections and 520 unmatched rows. Exit 2 indicates review is required for this Markdown comparison.
- Run `py -3 -B tools/studio_stress.py C:/blab/studio-stress-4489 audit stress/results/baseline.md`. The [0872](../perf/0872-studio.md) Windows plan and current registry match in all 67 section names and source file digest (`6f1a6dc2a71bb0868ebc284a48550d95cb2f49317df742740d6a57936f2cc28c`). All 67 receipts validated. Paint failed to start, Research was unavailable and bake, lightmap_quality and responsiveness logged A-Trous fallback. All four Smart UV timings validated. Review remains required. The 606 unmatched Windows rows and the previously reported 520 Linux rows have no regression classification.
- For each platform separately, prepare two fresh external roots with `tools/studio_stress.py ROOT prepare EXE --review EVIDENCE --configuration LABEL --threads 4`. Use the same reviewed host, device, libraries and build flags label within a pair. Under Hub scheduling run `tools/studio_stress.py ROOT run all` on each reviewed revision, then `tools/studio_stress.py CANDIDATE audit BASE_ROOT`. Keep both roots and JSON output. Labels are operator attestations. Check the actual machine and build records independently. A Markdown baseline alone always gives triage output and exit 2.

Hub verification remains open for fresh Windows and Linux baselines, native correctness, device use and independent review. No speedup claimed.
