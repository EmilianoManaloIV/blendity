# 0872: Final registered stress coverage

- **Status:** in review
- **Authorization:** owner-approved Studio 1.2.1 plan, assigned by Hub
- **Requirements:** Q-01 through Q-07, B-06
- **Decisions:** ADR 0056, 0105, 0123, 0134
- **Implementation:** evidence tooling, coordinated execution through Hub
- **PR:** [#548](https://github.com/EmilianoManaloIV/blendity/pull/548)

## Goal
Account for every section registered by the reviewed build and prioritize measured bottlenecks without treating missing hardware or a skipped route as passing.

## Scope
- Use the [stress registry](../../stress/stress_main.cpp), full reports and fresh temporary projects per requested section after independent review.
- Exclude source changes to the native runner, quick-mode substitutes and automatic release approval.

## Likely files
- tools/studio_stress.py, tools/test_studio_stress.py and tools/test_studio_stress_timing.py

## Acceptance criteria
1. Derive the inventory from the exact reviewed source. Include named-only and windowed cases. Check complete start and finish markers for each requested name despite substring selection.
2. Require external scratch, full mode, distinct projects, source and executable identity, retained raw logs, Markdown and CSV. Preserve failures and surface skipped and unsupported paths separately.
3. Use existing comparison rules and rank slow rows in common units with source locations. Check geometry and other correctness counters independently. Report gaps, triage each issue and rerun affected cases and the final suite after fixes.
4. Rank only unambiguous milliseconds or seconds. Exclude possessive labels, rates and counts. Treat the two vertex group timing rows appended under the operator checks as pairs of durations only when their native labels and shape match. Reject ambiguous variants and retain genuine counter findings, including Line Art budget misses.

## Tests and checks to run
Synthetic registry and receipt checks, including damaged and incomplete runs. Hub runs the final Windows and Linux suites after review, with GPU and display windows reserved separately. Compare against matching hardware and settings and retain affected unit groups and full CI evidence.

## Risks and edge cases
The default suite omits named workloads. A zero exit can still mean unsupported hardware or failed correctness counters. Some runtime reports contain several sections. Avoid counting overlapping invocations twice.

## Documentation to update
Include tool and performance entries in changelog.d/0872-final-stress.md.

## Outcome
All 134 section receipts verified at native revision 44891412. Both audits require review. All 30 Studio tooling tests passed.

### Execution and interpretation

The [offline inventory](../../tools/studio_stress.py) found 67 unique names at 397de2fb. The [native entry point](../../stress/stress_main.cpp) uses substring matching, includes extra opt-in sections and sets the project and trash under its own temporary directory. The runner assigns each requested name a new directory and temporary root. Run the commands below only from the clean reviewed revision with a matching release build in a reserved window. Use a different root per platform, revision and repeat. The executable digest and source revision identify the inputs. The operator supplies the build and review evidence.

```text
py -3 -B tools/studio_stress.py NEW_DIRECTORY list
py -3 -B tools/studio_stress.py NEW_DIRECTORY prepare STRESS_EXE --review "review and clean build log paths" --threads 4
py -3 -B tools/studio_stress.py NEW_DIRECTORY run all
py -3 -B tools/studio_stress.py NEW_DIRECTORY audit MATCHING_BASELINE.md
```

For split device windows, replace `all` with one or more registered names in each batch. Include all names across the batches. Reserve GPU time for overlapping selectors too. Existing output directories are refused. After interruptions, retain the entire directory and schedule a fresh final run. Record every unsupported device or display with its reason and next verification environment.

Keep plan.json, per-name exit.json, run.log, Markdown and CSV files and the JSON audit output. The latter ranks reported milliseconds and seconds converted to milliseconds, preserving section, table, row, occurrence and column. Repeated table titles in substring runs favor the longer selector. Compare totals to totals and frame columns to frames. Group by workflow frequency before deciding what to optimize. Map every proposed fix to a profile, output comparison and [controlled rerun](0864-studio-pairs.md). Compare CPU and process peaks using that protocol. The stress tables alone lack uniform CPU and memory counters.

Exit 2 indicates missing or inconsistent evidence or lines flagged for manual review. Inspect the raw logs and tables for actual failures, unsupported routes, invalid geometry, missed frames and counters even when no keyword matches. Exit 1 indicates new budget or regression findings under [the existing comparison rules](../../tools/perf_suite.py). Exit 0 describes report checks only. Require independent review of coverage, output parity and correctness before drawing a release conclusion.

Offline checks passed with `py -3 -B tools/test_studio_stress.py` (eight cases) and `py -3 -B tools/test_perf_suite.py`. The table reader now closes each report after parsing. No native run or ranking is claimed.

### Review follow-up
Check the reported worker count against the plan and match Markdown rows to the native CSV. Surface unmatched timing rows and nonzero geometry counters separately, including findings from repeated sections before deduplication. Preserve extra CSV-only operations from the native survey.

Set the thread limit within available concurrency. A report with a different actual count or missing CSV evidence is incomplete. Exit 2 also covers unmatched_rows, where the section, header, label and occurrence have no corresponding usable positive baseline value. Review new or renamed rows and zero-valued baselines separately. The auditor flags known correctness counters before timing deduplication. Check other counters manually.

Native checks also report problem counts in narrative notes. Require review for positive counts in Markdown or the console log, including two-digit counts. An explicit zero alone is not a failure.

## Windows geometry and editor checks at 44891412

The full-library Windows run used four threads and fresh projects. The reviewed executable SHA-256 was 1b9401f6de336b784858af88a62f842e399e61028454d05fe5467bda178454da. The first six registered sections completed in full mode.

| Section | Observed result |
| --- | --- |
| editor_ui, editor_render, editor_fuzz | All completed. The fuzz run sent 10,621 events over 6,000 frames with no crash, stale image or missed change. |
| pushpull | 26,620 operations, zero problems and 394 results with new overlaps. |
| modifiers_ngon | 11,540 operations and 510 shapes, zero problems. Bind took 511 ms against a 200 ms target. Deformation took 2.50 ms against 5 ms. |
| curved | 5,032 operations, six zero-area findings and 67 results with new overlaps. Four involved recess, one bevel and one merge. Of 236 projected draws, 82 were refused, with no reported problems or overlaps. |

The aggregate problem and overlap counts match [rounds 584 and 621](../../CHANGELOG.md). Equal totals do not prove identical individual cases. The bind target miss is open for comparison. These results cover the initial sections only.

## Receipt parsing follow-up

The Windows audit of 44891412 rejected three full runs. In curved/run.log line 158 the completion marker follows one space from buffered console output. In modifiers_ngon and unity_export the native writer includes two leading spaces in several row labels. Preserve those spaces when matching Markdown to CSV. The timing comparison separately uses trimmed labels.

Accept horizontal indentation before complete progress markers. Retain checks on marker names, pairing, ordering and duplicates. Compare each native table row with its CSV counterpart including indentation, quoted cells, numeric values and multiplicity. Exercise the observed formats and negative controls with synthetic receipts, then have the Hub audit the unchanged run directory again. A recovered receipt must still expose nonzero counters for review.

The Linux curved log at 44891412 lines 153–154 has a complete stderr completion marker inside a buffered stdout note. Accept this form only when joining the prefix and next line reproduces a native note from the same Markdown report exactly (line 287 here). Reject embedded starts, unrelated text, changed continuations and malformed or duplicate markers. Keep the original logs, line numbers and hashes.

### Full survey

See the [cross-platform survey and matched controls](../perf/0872-studio.md). All 67 registered sections ran on each configuration. The corrected checker verified the original reports without changing native inputs. Both audits require review for unsupported routes, unmatched rows and findings. The audit exit code remains 2.

### Timing interpretation

Exclude fixed target and budget columns and unstarted workloads from measurement comparisons. Retain the source lines for missed starts and unmet targets. Label the short Smart UV torus rows with the operation the runner actually measures. Verify with synthetic reports and repeat the audit against all original files.

### Supplemental verification

See the [supplemental report](../perf/0872-supplement.md) for findings at 8dd43c8f.

Collect the 0867 external reader and 0871, 0873, 0874, 0876 and 0879 functional and timing evidence separately from the 67 registered sections. Record the native source, runtime, independent checks, negative controls and unmeasured cases. Include a Godot material transfer note in the project guide. Verify the report against the preserved Hub receipts and check links and changelog applicability before publishing.
