# 0666 Two-core CPU transparency measurements

The baseline was the #516 source at `dcb87f08`. The candidate replaces only CPU transparency traversal in that source. Both scratch executables use the same release Linux object bank and add the same buffered frame and transparent-pass timers. The runner verified affinity to WSL CPUs 0 and 2, on different core IDs, an 8 GiB cgroup memory limit and zero swap. The headless CPU viewport is 1280 × 720 on Low. This measures editor work on the host CPU without an on-screen presentation interval.

## Matched results

Each pair uses a deterministic two-layer glTF grid, three 30-movement orbits and fresh scratch settings. Both pairs ran in exclusive timing windows. The second pair reversed executable order. Each table cell spans the six samples for that executable. p95 and p99 cover 29 steady movements per sample. Deadline counts also include first movement, release and the following frame. A frame at or above 1000 / 144 ms uses the whole 144 FPS budget.

| Fixture | Stock p95, candidate p95 | Stock p99, candidate p99 | Stock misses, candidate misses |
|---|---:|---:|---:|
| 4,096 opaque | 6.64–7.00, 6.63–8.24 ms | 6.77–7.80, 6.68–9.02 ms | 6, 23 / 192 |
| 4,096 blended | 9.83–11.65, 9.00–9.98 ms | 9.99–12.35, 9.11–10.08 ms | 186, 186 / 192 |
| 16,384 opaque | 7.80–8.52, 8.04–8.76 ms | 7.88–9.08, 8.19–9.24 ms | 185, 186 / 192 |
| 16,384 blended | 15.15–16.85, 11.85–13.31 ms | 15.41–17.25, 12.15–14.49 ms | 186, 186 / 192 |

The 4,096-triangle transparent pass fell from median 4.23–4.46 ms to 3.51–3.66 ms. The 16,384-triangle pass fell from median 8.64–9.16 ms to 5.63–5.91 ms. The CPU transparency timer was zero for both opaque controls, whose end-to-end timings varied between runs. The dense fixtures are still over the frame budget.

All four sampled Scene regions matched byte for byte in the first pair. Three reverse-order comparisons differed at 30 of 80,000 pixels in an 8 × 5 strip at the top of the sampled region. Same-executable repeats reproduced the confined variation, including in the opaque controls. The remaining pixels matched. The initial dependency-free Windows build passed all 170 focused checks for exact color, depth and picking under fixed inputs.

[Original order, stock frames](D:/Blendity-agent-scratch/0666/trace-stock-dense/frame-summary.json) · [Original order, candidate frames](D:/Blendity-agent-scratch/0666/trace-candidate-dense/frame-summary.json) · [Reverse order, stock frames](D:/Blendity-agent-scratch/0666/trace-stock-reverse/frame-summary.json) · [Reverse order, candidate frames](D:/Blendity-agent-scratch/0666/trace-candidate-reverse/frame-summary.json) · [First quiet window](C:/blab/0666-paired-transparency.log) · [Reversed quiet window](C:/blab/0666-reverse-transparency.log)

## Final heavy-overlap and dense comparison

The final candidate uses one sorted triangle loop for both paths. The comparison ran stock, candidate, candidate and stock in one quiet window. Each range covers six orbits per executable. The two heavy-overlap fixtures fill large areas of the viewport and use the bounded sorted fallback.

| Fixture | Stock frame p50 / p95 / p99 ranges (ms) | Candidate frame p50 / p95 / p99 ranges (ms) | Worst frame, stock / candidate (ms) | At or over budget, stock / candidate | Peak RSS, stock / candidate (KiB) |
|---|---|---|---:|---:|---:|
| 24 blended triangles, heavy overlap | 18.60–19.55 / 21.02–22.11 / 21.21–22.72 | 18.75–19.32 / 21.34–22.66 / 21.41–34.09 | 23.05 / 38.39 | 186 / 186 | 48,668 / 48,948 |
| 1,536 blended triangles, heavy overlap | 21.48–22.85 / 23.26–24.78 / 23.30–39.29 | 20.92–21.95 / 23.14–24.73 / 23.34–39.33 | 44.92 / 45.55 | 186 / 186 | 50,228 / 50,100 |
| 4,096 opaque triangles | 6.14–7.02 / 6.39–8.44 / 6.58–9.09 | 6.15–6.66 / 6.51–7.08 / 6.54–7.49 | 9.27 / 7.63 | 44 / 9 | 53,472 / 53,380 |
| 4,096 blended triangles | 9.15–9.66 / 9.77–10.99 / 10.02–11.93 | 8.38–8.63 / 9.05–9.60 / 9.24–10.54 | 12.21 / 10.97 | 186 / 186 | 52,072 / 52,120 |
| 16,384 opaque triangles | 7.25–8.22 / 7.59–9.24 / 7.64–9.94 | 7.21–7.42 / 7.57–7.89 / 7.78–8.33 | 10.15 / 8.61 | 184 / 184 | 64,764 / 64,880 |
| 16,384 blended triangles | 14.05–15.18 / 14.93–16.92 / 15.08–17.84 | 10.49–10.83 / 11.17–13.58 / 11.22–15.09 | 18.16 / 15.60 | 186 / 186 | 61,580 / 61,112 |

The dense 16,384-triangle transparent-pass median fell from 8.70–9.47 ms to 5.46–5.82 ms. The longest candidate outlier on the 24-triangle fixture reached 38.39 ms. Its typical pass medians overlapped the stock ranges in both orders (13.89–14.35 ms stock, 13.85–14.54 ms candidate). The 1,536-triangle pass medians overlapped as well (16.26–17.19 ms stock, 16.16–17.16 ms candidate). The consistent heavy-overlap slowdown from the earlier version did not recur after both paths shared one loop.

The tested screenshot regions for both heavy-overlap workloads were byte-identical across all four runs. The dense captures differed at up to 58 of 80,000 pixels in a five-row strip at the top of the sampled region. That same strip varied in both opaque controls and same-executable repeats. Fixed-input renderer tests compare complete RGB, depth and ID planes separately.

The raw frame summaries, peak memory and per-interval deadline counts are in the `flat-{overlap,dense}-{stock-a,candidate-a,candidate-b,stock-b}` scratch folders. The window log is `0666-flattened-abba.log`.
## Local verification for tasks 0666–0668

| Release build | Render | Modeling | GPU | Editor |
|---|---:|---:|---:|---:|
| Windows, dependency-free | 40,706 | 32,919 | 186 | 4,470 |
| Windows, Blender libraries | 40,827 | 35,242 | 2,716 | 4,496 |
| WSL Linux, dependency-free | 40,721 | 32,919 | 187 | 4,448 |

All checks in the table passed on the exact joined candidate after the final transparency update. Each configuration also passed the 170, 75 and 229 focused checks for rounds 0666, 0667 and 0668 respectively. The release logs live under `windows-dep-flat-*`, `windows-libs-flat-*` and `linux-flat-*` in the scratch evidence directory.

The command, action and window coverage audit found 398 entries and zero uncovered. The additional widget-label audit reports the same 173 pre-existing gaps on stock and candidate. The command sweep, UI consistency, KLM, Unity metadata, cited books, performance-suite and benchmark audits passed. Hosted unit and sanitizer checks run on the published head.
