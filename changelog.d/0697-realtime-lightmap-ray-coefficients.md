## 2026-12-12 (round 697): Reuse ray coefficients in CPU realtime lightmap gathers

**Asked:** Reduce CPU work during a realtime lightmap update while preserving the gathered light, sky and published atlas.

**Changed (task 0697)**

- Prepare the hemisphere coefficients once per CPU batch with at least 32 texels. Its workers share up to 6 KiB of immutable coefficients until that batch finishes.

**Checked:** On #528 Linux, matched ordinary releases produced identical direct and dense Editor outputs. Joined #531 Linux and dependency-free Windows passed the affected groups and quick stress. On #534 Linux and both Windows flavors, the direct and dense comparisons matched. Each Windows arm passed its affected groups (55,095 dependency-free and 55,118 optional). All Windows quick sections completed. The original Windows aggregate gates rejected unequal elapsed-time flags in Filters. The offline CPU functional comparison passed for both flavors and preserved those flags and the original exits. Joined Linux groups and stress passed.

<!-- docs/PERFORMANCE.md -->
append:
## Round 697 CPU realtime lightmap gather

Matched two-core Linux trials saved 2.25–4.68 ms per 16,384-texel batch including coefficient preparation. Dense full-slice headless Editor frame medians improved by 5.147 and 1.417 ms across the two orders, beyond 0.741 ms of stock drift. Every full slice still exceeded 6.944 ms. [Measurements and controls](perf/0697-realtime-lightmap-ray-coefficients.md)
