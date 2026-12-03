## 2026-12-03 (round 666): Reduce CPU transparency work across row bands

**Asked:** Lower frame work on a two-core machine with limited graphics and 8 GiB of RAM.

**Changed (task 0666)**

- Compute clipped triangle bounds and barycentric constants once, then traverse each band's ordered references. Use the same sorted traversal with bounded scratch memory when overlap makes binning expensive.

**Checked:** The large blended fixture's transparent pass fell from 8.70–9.47 ms to 5.46–5.82 ms in the matched timing window. The heavy-overlap fallback kept exact output in the fixed-input tests and stable median pass time in both timing orders.

<!-- docs/PERFORMANCE.md -->
append:
## Round 666 — reuse CPU transparency bounds across row bands

The CPU transparent pass keeps the stable blend order when visiting bands. It builds only bounded band references and retains a sorted scan for heavy overlap. At 1280 × 720 on the constrained two-core CPU viewport, the 16,384-triangle blended fixture's frame p95 fell from 14.93–16.92 ms to 11.17–13.58 ms. Dense headless work remains above the 6.94 ms target for 144 FPS.
