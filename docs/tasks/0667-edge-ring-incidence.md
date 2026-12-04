# 0667: Keep Edge Ring within stored topology and reuse incidence construction

- **Status:** in review
- **Authorization:** The owner assigned the cross-application performance and bug audit in the Hub. The owner approved this spec in the Blendity Hub.
- **Requirements:** R-02, R-08. The topology work supports the separate two-core performance goal.
- **Decisions:** None needed. Keep the established mesh layout and main-thread cache contract.
- **Implementation:** Modeling implementer with independent test and review. Owns the incident-face helper and Edge Ring consumers.
- **PR:** [Task branch review targeting main](https://github.com/EmilianoManaloIV/blendity/pulls?q=is%3Apr%20head%3Atask%2F0667-edge-ring-incidence).

## Goal

Make Edge Ring deterministic on non-manifold topology and reuse existing vertex-to-face construction where ownership and invalidation permit.

## Scope

- In: Separate bounded face iteration from total unique incidence. Stop quad traversal at an ambiguous crossing. Share construction with the established vertex-to-face table in compatible immutable or main-thread paths.
- Out: Altering unrelated loop or selection semantics, or replacing owned worker snapshots with main-thread cache references.

## Likely files

- `src/scene/mesh_internal.h`, `src/scene/mesh.cpp`, `src/scene/mesh_tools2.cpp` and `tests/test_modeling.cpp`.
- `changelog.d/0667-edge-ring-incidence.md` and a measured report if the optimization survives comparison.

## Acceptance criteria

1. Quad ring traversal preserves the existing result on open and manifold inputs. It does not continue through an ambiguous crossing or read more than the stored face capacity.
2. Cover edges with at least seven incident faces, repeated corner references, loose edges and a standard quad grid. Verify a distinct face count even after retained slots fill.
3. Keep worker and mutation paths on owned topology snapshots where needed. Compare cold and warm allocation and traversal time before retaining any helper change.

## Tests and checks to run

- Run modeling and editor groups on supported local Windows and Ubuntu WSL builds, and the full hosted suite. Run the modeling stress sections that exercise Edge Ring and non-manifold input.
- Measure small and dense quad grids under the same two-core constraints as task 0666.

## Risks and edge cases

- Total unique incidence differs from edge occurrences in degenerate faces. Preserve each caller's contract.
- Retaining a cache may increase memory or cold cost. Record both cold and warmed results.

## Documentation to update

- Add the round fragment, including measured performance only when established. Record exact ring behavior and the cache ownership decision in this spec.

## Outcome

The original traversal used total incidence as the bound for a list with six retained slots. The revised traversal stops at an ambiguous crossing. Edge Loop and Edge Ring borrow the existing main-thread vertex-to-face cache for a synchronous read. Worker and mutation paths retain owned snapshots.

On a 65,536-face quad grid, two quiet run orders gave stock cold medians of 1.105–1.117 ms and candidate cold medians of 1.574–1.580 ms. Constructing the reusable adjacency table accounts for the extra initial work. With the same topology already cached, traversal fell from 0.687–0.711 ms to 0.0091–0.0092 ms. The ring followed the same trail, and the slowest candidate cold sample took 1.896 ms. WSL CPUs 0 and 2 had distinct core IDs, with an 8 GiB cgroup ceiling and zero swap.

All 75 focused checks passed on dependency-free Windows and WSL Linux and on Windows with the optional libraries. The joined modeling and editor groups passed in all three configurations. The modeling scale run kept zero doubled vertices and edges in its overlap control. The modifiers_ngon run kept zero problems across 7,902 operations and 90 shapes. Curved stress kept the same pre-existing torus Merge by Distance zero-area result (1 → 1) and overlap count (24 → 24), across 1,930 stock and 1,934 joined operations. The timing records are `modeling-pair-summary.json` and `modeling-reverse-summary.json` under the task’s scratch evidence directory.
