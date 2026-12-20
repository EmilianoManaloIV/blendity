# 0838: UV packing choices

- **Status:** in review
- **Authorization:** owner request for faster UVs and more efficient packing methods via Hub
- **Requirements:** R-04
- **Decisions:** ADR 0185
- **Implementation:** UV packing worker with Hub integration and review
- **PR:** [#544](https://github.com/EmilianoManaloIV/blendity/pull/544)

## Goal
Give artists a quick orientation-preserving pack and a denser search without changing existing workflows.

## Scope
Keep Pack, automatic unwrap packing, material and selection masks and Adjust Last. Exclude shape nesting, UDIMs and new unwrap solvers.

## Likely files
Scene uv, editor uv_editor and adjust_last, tests/test_modeling and focused benchmark.

## Acceptance criteria
1. Quick preserves orientation. Compact keeps the legacy candidate and matches or improves its scale.
2. Check spacing, 0 to 1 bounds, masked faces, deterministic replay and a measured coverage improvement.
3. Compare actual pack timings on synthetic geometry. Keep existing tests passing.

## Tests and checks to run
Focused Windows CPU probe. Hub runs modeling, editor, editor stress and platform checks on integration.

## Risks and edge cases
Collapsed islands, excessive requested margins, F9 and narrow toolbar overflow.

## Documentation to update
UV packing guide and changelog fragment.

## Outcome
MSVC 19.51 x64 /O2, Windows, dependency-free. The two tests at the end of tests/test_modeling.cpp
passed 98 checks in an extracted runner. Syntax checks passed for both changed editor files and the modeling suite.
Independent review approved. Modeling passed 36,316 checks on Windows with libraries and 33,993 each on reduced Windows and Linux builds. The live interface sweep passed on all three builds. The focused tests do not time the F9 controls.

### Focused benchmark

[0838-uv-pack.cpp](../../tools/bench/0838-uv-pack.cpp) measures pack_islands, including island discovery.
Use src/scene as an include directory and link with the engine, excluding application entry points.
Build against e8cc80d8 with UV_LEGACY defined for the baseline. Build without it for the candidate.
This narrow run compiled the real uv.cpp and jobs.cpp with the required Mesh and hardware_threads definitions
extracted from mesh.cpp and core.cpp. Setup and UV restoration were outside the timer. One warmup then
11 measured calls per method in rotating order. Two launches each in baseline, candidate, candidate, baseline order.
Times below are the two medians in milliseconds. Coverage sums signed polygon areas in the tile on these
non-overlapping synthetic inputs. Margin was 0.001.

| Mesh | Baseline | Standard | Quick | Compact |
| --- | --- | --- | --- | --- |
| 10,000 separate quads | 5.41 / 5.19 | 3.30 / 3.70 | 1.51 / 1.70 | 3.44 / 3.61 |
| Quad coverage | 49.82% | 49.82% | 42.63% | 53.51% |
| Eight 1,024-corner ellipses | 7.49 / 7.29 | 7.76 / 7.87 | 0.16 / 0.17 | 7.66 / 7.90 |
| Ellipse coverage | 45.75% | 45.75% | 45.75% | 46.20% |

Standard improved the many-island case. Its curved case ran slightly slower and still performs a quadratic
hull scan. Quick bypasses that cost. These are focused CPU observations on a shared machine. They exclude
the editor snapshot, undo and redraw, and do not establish an end-to-end speedup.
