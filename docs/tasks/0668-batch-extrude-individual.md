# 0668: Batch Extrude Individual without repeating region scans

- **Status:** in review
- **Authorization:** The owner assigned the cross-application performance audit in the Hub. The owner approved this spec in the Blendity Hub.
- **Requirements:** R-02, R-08. Measure modeling action latency separately from frame cadence.
- **Decisions:** Existing mesh and operator contracts apply. No new architectural decision is required for batching the same edit.
- **Implementation:** Modeling implementer with separate test and review. Coordinate shared files with task 0667.
- **PR:** [Task branch review targeting main](https://github.com/EmilianoManaloIV/blendity/pulls?q=is%3Apr%20head%3Atask%2F0668-batch-extrude-individual).

## Goal

Keep Extrude Individual responsive as the selected face count grows. Preserve the existing geometry and edit behavior.

## Scope

- In: Measure repeated Extrude Region work in Extrude Individual. Batch ordered independent wedges when exact parity is demonstrated.
- Out: Changing Extrude Region behavior, topology semantics, or unrelated modeling operators.

## Likely files

- `src/scene/mesh_tools2.cpp`, `src/scene/mesh.cpp` and `tests/test_modeling.cpp`.
- `changelog.d/0668-batch-extrude-individual.md` and an associated performance report.

## Acceptance criteria

1. Compare exact geometry, element ordering and selection, UVs, corner colours, vertex attributes, undo and F9 rerun with the original path on flat, curved, adjacent and non-manifold selections.
2. Measure 100, 1,000 and 5,000 selected faces on matched cold and warm inputs under the two-core, 8 GiB profile. Record total operation time, the longest interactive frame and peak memory separately.
3. Require a repeatable reduction in the large cases with no unexplained small-case regression. Count this as a verified root cause only after reference parity passes.

## Tests and checks to run

- Run modeling and editor groups on supported local Windows and Ubuntu WSL builds and the full hosted suite.
- Run relevant geometry stress with equal fixtures and compare problem and overlap counts.

## Risks and edge cases

- Selected adjacent faces are still extruded individually. Vertex attributes and corner seams must stay associated with the original face.
- Intermediate compaction may influence later face IDs. Preserve resulting selection and order even when batching.
- Coordinate the file boundary with task 0667 before overlapping implementation.

## Documentation to update

- Add the round fragment with measured scaling and exact behavior. Record the control revision, fixtures and parity results here.

## Outcome

The current operation invokes a region extrusion per selected face over a growing mesh. The historical tool sweep measured 23.5 ms on its fixture. On the current #516 stock editor with two verified WSL cores, the time from dispatch through the operation marker was 3.7–4.0 ms for 100 selected faces, 24.3–26.0 ms for 1,000, and 523.5–526.7 ms for 5,000. Three fresh processes at each size added exactly four side faces per selected quad. These one-shot measurements include the normal editor command and undo path. [Current constrained operation baseline](D:/Blendity-agent-scratch/0666/baseline-extrude/result.json) [Caller](../../src/scene/mesh_tools2.cpp#L409) · [Region implementation](../../src/scene/mesh.cpp#L2790) · [Existing test](../../tests/test_modeling.cpp#L1036) · [Historical sweep](../perf/sweep-504-tables.md#L757)

### Matched results

The same #516 stock and joined release editors ran fresh generated fixtures in both executable orders. WSL exposed two distinct core IDs, enforced an 8 GiB cgroup ceiling and disabled swap. The command used the operator’s default 0.5 distance.

| Selected quads | Stock action median | Joined action median |
|---|---:|---:|
| 100 | 2.6 ms | 2.2–2.3 ms |
| 1,000 | 22.9–24.1 ms | 3.3–3.4 ms |
| 5,000 | 501.0–537.3 ms | 7.9–8.1 ms |
| 5,000 after undo | 506.5–517.1 ms | 7.5–8.0 ms |

At 5,000 faces, the first-redraw median for the longest frame in each trial was 39.5–41.2 ms on stock and 38.9–41.1 ms on the joined build. The largest observed value was 44.9 ms stock and 46.3 ms joined. With the default overlap overlay enabled, median redraw after the repeated operation rose from 34.9–35.3 ms to 54.6–56.3 ms. Traces showed the asynchronous overlap check still active at the candidate redraw. The display switch skips both the check and its drawing, so the diagnostic does not isolate their respective costs. In a separate paired diagnostic with overlap display disabled, repeat redraws were 33.0–33.7 ms on stock and 31.0–33.7 ms on the candidate. The saved mesh sections were byte-identical in all six diagnostic runs, with SHA-256 `dd78bc149f1ac66aa7386389fc7bee7a28435e62a9df732b49485cf658b1d810`. The product retains the default overlay behavior. Peak editor RSS for the 5,000-face fixture was 98,112–98,384 KiB on stock and 97,820–97,876 KiB on the joined build.

All 229 focused checks passed on dependency-free Windows and WSL Linux and on Windows with the optional libraries. These checks include exact output and attributes, Undo, and the Adjust Last panel with F9. The joined modeling and editor groups passed in all three configurations. The modeling scale run kept zero doubled vertices and edges in its overlap control. The modifiers_ngon run kept zero problems across 7,902 operations and 90 shapes. Curved stress kept the same pre-existing torus Merge by Distance zero-area result (1 → 1) and overlap count (24 → 24), across 1,930 stock and 1,934 joined operations. The rounded box accounted for the four extra operations and kept its eight refusals and four new overlaps. Its separate 178 projected draws kept 61 refusals and zero problems. The timing records are `modeling-pair-summary.json`, `modeling-reverse-summary.json` and `extrude-no-overlap-*/result.json` under the task’s scratch evidence directory.
