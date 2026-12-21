# 0922: Repeated texels in live paint

- **Status:** in review
- **Authorization:** 1.2.2 tasks 0892 and 0896, follow-up from 0919
- **Requirements:** R-04, Q-03, Q-04, Q-06
- **Decisions:** ADR 0123 and ADR 0134
- **PR:** #549

## Scope

Reduce repeated sampling work on flat areas of a surface without inferring that a map stays constant. Within one four-texel 8-bit footprint, decode once when all four packed values match. Keep interpolation and addressing exact for unequal samples, all wrap modes and HDR. Do not cache across calls or alter material settings. Validate by comparison to the existing fetch and interpolation reference on multiple sizes, alpha, sRGB, filtering and edge cases. Test a mixed survey and collect paired evidence from the 100k-face paint workflow. Require independent review, identical live output and a measured benefit before integration.

## Outcome

72 checks passed against the direct reference. The mixed and flat sampling probes preserved their sums. All 42 scene captures matched exactly, including depth and IDs. Shading improved in four paired blocks. Randomized throughput was inconclusive.

Independent source review found no outstanding issues. The combined changes passed clean Windows release builds with and without optional libraries, incremental Linux release tests and focused Linux ASan and UBSan checks. See [live paint results](../perf/0910-results.md#live-paint-after-0919) for controls, limitations and group counts.
