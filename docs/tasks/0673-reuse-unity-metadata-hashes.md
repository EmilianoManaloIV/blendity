# 0673: Reuse verified recent metadata hashes in the Unity GUID index

- **Status:** in review
- **Authorization:** The owner approved the performance and correctness batch in the Blendity Hub on 2026-12-03.
- **Requirements:** R-06, Q-04
- **Decisions:** Preserve the existing same-tick GUID invalidation, verification window and byte budget. Document the observation boundary if choosing to reuse a current digest.
- **Implementation:** Unity importer implementer with independent testing and review. Independent of the viewport and material rounds.
- **PR:** Pending. Targets main.

## Goal

Avoid reading and hashing the same recent Unity metadata twice when validating a kept GUID index. Continue detecting GUID edits within one filesystem clock tick.

## Scope

- In: Evaluate reusing the digest already captured during the current signature pass when checking the corresponding previous recent entry. Keep the existing explicit verification path for older or uncertain entries and for changed identities. Validate observed content and normal scene import.
- Out: Changes to scene parsing, GUID normalization, import formats, old cache expiration, texture handling, material semantics and broad filesystem notification architecture.

## Likely files

- `src/editor/unity_scene_ui.cpp` and `tests/test_assets.cpp`.
- `changelog.d/0673-reuse-unity-metadata-hashes.md` and a timing record if a candidate is retained.

## Acceptance criteria

1. On an unchanged immediate reimport, show the same reused index pointer and imported scene with one content read for each proven duplicate recent path. Preserve fallback verification for prior paths no longer in the current recent set and handle changed metadata or read failure without stale reuse.
2. Detect same-size GUID replacement with the original write time restored. Cover metadata changing during validation, touched and aged entries, removed files, marker files, a nonregular path, and the current 32 MiB limit. Keep the existing fallback wherever the current observation cannot support reuse.
3. Verify matching cold/warm Unity scene results and a repeatable reduction in measured index work. Report content read count and bytes separately from total import wall time. Keep the existing implementation if a proposed observation boundary weakens correctness.

## Tests and checks to run

- Run the same-tick equal-size GUID regression and focused import tests.
- Compare both measured fixture sizes and the native `unity_export` stress phases. Keep both executable orders and use distinct scratch roots.
- Run local Windows and Linux affected groups and the full hosted suite.

## Risks and edge cases

- Content can change between a signature read and the prior-verification pass. These passes do not form an atomic snapshot. Make revalidation conservative and verify all fallback paths.
- A different write time or an aged entry can change the set of files in the current recent list. Absence from that list does not prove that a previous digest is still valid.
- Large synthetic metadata exercises payload size and is not a measure of all production import timings.

## Documentation to update

- Record exact revalidation behavior, test evidence and any tradeoff. Add the task changelog fragment for a retained change.

## Outcome

A scratch-only single-translation-unit relink of the exact `de24c897` release bank verified the current behavior. Each of four unchanged runs with 300 freshly written metadata files kept the index and recorded 300 content reads during the current signature followed by 300 more in prior verification. For 16 KiB entries, each pass read 4,915,200 bytes. The 64-byte fixture recorded 19,200 bytes per pass. Instrumented unchanged checks took 16.27–16.48 ms and 6.24–6.26 ms respectively. Those times include the full validation path and cannot be credited entirely to duplicate reads.

The rewrite case detected a new GUID with equal size, restored write time and the same POSIX ctime second in all four trials. The unmodified focused unit passed four checks. The stock native 10,000-object stress fixture's kept index phase took 22.5 ms. [Signature and prior verification](../../src/editor/unity_scene_ui.cpp) · [Existing regression](../../tests/test_assets.cpp)

The untouched same-tick rewrite test also passed all four checks on the dependency-free Windows release. This corroborates the existing validation contract across the two platforms.

The candidate's matched WSL diagnostic preserved the signed index on an unchanged lookup. For 300 freshly written 2 KiB files it read 300 files and 614,400 bytes in prior verification, compared with 600 reads and 1,228,800 bytes across both passes on stock. Both builds still read all 300 files on the fresh lookup and found a newly added GUID after invalidation. With 16 files aged beyond the recent window, both reused the index after 16 prior reads. The candidate also detected a changed GUID with the same length, write time and POSIX ctime second. The instrumented functional runs shared the machine with other builds. A quiet paired timing run remains necessary to verify the hit benefit and the cost of the fallback walk.

The checked cache now requires a complete metadata walk before reusing or signing an index. A failed walk returns the usual best-effort index and leaves it unsigned. The new missing-directory regression covers failure, recovery and a subsequent hit. The production change and fixture passed independent review. Final editor and unit verification remains pending.

The revised diagnostic ran on native WSL storage with cores 0 and 2, an 8 GiB memory ceiling and zero swap. Each size used three stock/candidate/candidate/stock blocks at 300 metadata files, yielding six observations per build. The quiet window recorded no interfering build or test processes.

| Median index phase | Stock, 64 B | Candidate, 64 B | Stock, 16 KiB | Candidate, 16 KiB |
| --- | ---: | ---: | ---: | ---: |
| First lookup | 10.71 ms | 10.79 ms | 18.55 ms | 17.79 ms |
| Unchanged signed lookup | 6.27 ms | 3.90 ms | 15.37 ms | 8.33 ms |
| Same-root lookup after adding metadata | 8.38 ms | 9.93 ms | 15.51 ms | 17.44 ms |

The unchanged lookup read 600 files on stock and 300 on the candidate, for 38,400 versus 19,200 bytes at 64 B and 9,830,400 versus 4,915,200 bytes at 16 KiB. The changed-root paths both read 301 files. Their timing difference includes the candidate's second directory walk. These medians measure the indexed lookup in the diagnostic. Raw runs are `0673/timed-20261203-174727` under the scratch evidence root.

The full native Unity export/import stress section ran in three stock/candidate/candidate/stock blocks with six observations per build at each size. The warm GUID index median improved from 1.60 to 1.30 ms at 100 objects, 10.90 to 8.05 ms at 1,000, and 21.40 to 15.70 ms at 10,000. The corresponding warm whole calls were 31.80 to 31.55 ms, 81.70 to 78.30 ms, and 399.00 to 423.10 ms. The first import at 10,000 objects rose from 393.00 to 425.10 ms, with its index phase rising from 29.45 to 40.30 ms. All runs kept the index on warm import and reported zero Unity export/import problems. The large-case timing prevents claiming an end-to-end speedup. The separate full-scene comparison did not run because the performance section removes its synthetic Unity inputs during teardown. The raw timing is in scratch `0673-import/timing.json`.

The dependency-free Windows build produced both the editor and test executable with MSVC 14.51. The exact package passed six focused assertions, 3,591 asset checks and 4,466 editor checks. The separate scene parity harness now regenerates a deterministic fixture with the survey's 10,000 named cubes, 200 materials and 100 textures. Two generator runs matched across 722 files, and the comparison rejects unexpected serialized differences. Repeating the four actual scene saves remains queued.

The second candidate reuses the initial complete metadata enumeration on a definite same-root metadata mismatch. It rechecks recorded recent files before hashing and caps the retained paths independently of the 32 MiB hash budget. If the cache signature matches, the previous recent files still undergo the late content verification, including files that have aged out. Incomplete scans, incomplete hints, inconsistent metadata, backwards clock movement, and prior hash failures still use the fresh content-bearing scan. The metadata observation on the optimized miss is the earlier enumeration, as in the released implementation. GUID parsing still uses its existing separate sorted walk. A new unit covers a recent package marker added on a metadata miss and then rewritten with its original write time. Runtime, scene parity, and quiet warm/miss timing on this second candidate remain pending.

Both miss paths retain the opening age cutoff, matching the released lookup. A file that ages out during enumeration remains covered by the new digest list. If the clock moves backwards during a miss, the rebuilt index stays unsigned. The separate synthetic-clock fixture stages the age transition and checks digest membership on the optimized path, both fallback routes, and a backwards clock.

The synthetic-clock diagnostic compiled the pinned revised loader against the verified Linux object bank. It passed four deterministic age-boundary cases. The optimized metadata miss used one walk. Incomplete hints, a late previous-digest mismatch, and a backwards-clock miss each used the full two-walk route. All four retained the initially recent marker in the receipt after it aged past the opening window. Only the backwards-clock case left the rebuilt index unsigned. The diagnostic does not replace the normal product tests, complete-scene parity, or paired import timing. Evidence is in scratch `0673-age-cutoff/verification.log`.

The revised loader passed the separate 10,000-object Linux scene comparison. All four cold and warm saves from stock and the candidate shared one complete normalized scene hash. The exact same two pinned cores, 8 GiB ceiling and zero swap were used for the timing. Three stock/candidate/candidate/stock blocks yielded six measurements per build and size.

| Scene objects | First whole import, stock to candidate | First index phase | Warm whole import | Warm index phase |
| ---: | ---: | ---: | ---: | ---: |
| 100 | 45.35 to 43.20 ms | 3.10 to 3.35 ms | 32.90 to 31.85 ms | 1.50 to 1.30 ms |
| 1,000 | 77.90 to 85.05 ms | 14.75 to 18.05 ms | 85.35 to 79.00 ms | 10.95 to 8.10 ms |
| 10,000 | 399.00 to 386.35 ms | 30.25 to 35.35 ms | 429.90 to 398.80 ms | 22.55 to 15.65 ms |

Warm index and whole-import medians improved at all three sizes. The first index phase took longer at every size. The first 1,000-object whole import also took longer. The checked metadata and selected file revalidation work are in the index phase. The full-import measurements include other importer work. See scratch `0673-import-r2/timing.json` and `0673-import-r2/parity.json`. The normal optional-library Windows package passed 16 focused, 3,644 asset and 4,481 editor checks. The dependency-free Windows package passed 16 focused, 3,601 asset and 4,469 editor checks. The normal Linux release linked the editor, stress and tests and passed 16 focused assertions, 3,606 asset checks and 4,447 editor checks. The combined verification and exact read-count results follow.

The optional-library Windows build of the combined round passed 62 material, 16 Unity and 346 CPU shadow focused assertions. The existing nested Unity package export fixture failed in the deep test scratch layout. The same executable reproduced that failure with a long scratch root and passed with a short root. The complete assets and editor groups passed 3,706 and 4,486 checks with short scratch roots. These reruns used the same editor and test binaries. Evidence is in scratch `0673-import-r2/combined/path-control-6550a762`.

The exact revised loader retained the signed warm index while halving content reads from 600 to 300 for 300 freshly written files. At 64 bytes per file it read 19,200 bytes instead of 38,400, and at 16 KiB it read 4,915,200 instead of 9,830,400. Both builds read each aged file once through the prior verification route. See scratch `0673-r2-reads/receipts/publication-a/summary.json`.

The combined dependency-free Windows build passed 62 material, 16 Unity, 346 shadow, 3,663 asset and 4,469 editor checks. The combined Linux release passed 62 material, 16 Unity, 346 shadow, 3,668 asset and 4,447 editor checks. Both combined Windows variants and Linux built the editor and test targets from executable inputs identical to the publication tree. Evidence is in scratch `0673-import-r2/combined`.
