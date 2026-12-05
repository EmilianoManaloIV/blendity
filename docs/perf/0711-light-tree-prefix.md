# LightTree rebuilds with a shared left split prefix

Task 0711 evaluated the ascending prefix reuse in a two-core, 8 GiB, zero-swap Linux Release window. The stock and candidate builds share the exact #531 baseline and GCC flags. The only engine replacement in the candidate is the LightTree object. [Task](../tasks/0711-light-tree-prefix.md) · [Split selection](../../src/render/light_tree.cpp#L78) · [LightTree decision](../decisions/0121-light-tree.md)

## Direct rebuild measurements

The direct inputs have synthetic geometry. The 14,988-emitter case uses the same emitter count as the Rendered Camera Preview scene that led to this work. Each value below compares two separately launched ordinary processes. Every process performed a warm build and three measured rebuilds. Rendering, sampling and serialization sit outside these clocks.

| Emitters | Pair | Stock median | Candidate median | Time saved |
| ---: | :--- | ---: | ---: | ---: |
| 14,988 | Stock then candidate | 107.63 ms | 84.19 ms | 23.44 ms |
| 14,988 | Candidate then stock | 107.13 ms | 84.30 ms | 22.83 ms |
| 14,988 | Candidate then stock | 105.81 ms | 83.82 ms | 21.99 ms |
| 14,988 | Stock then candidate | 106.65 ms | 83.92 ms | 22.73 ms |
| 100,000 | Stock then candidate | 759.59 ms | 710.87 ms | 48.72 ms |
| 100,000 | Candidate then stock | 757.91 ms | 603.73 ms | 154.18 ms |
| 100,000 | Candidate then stock | 756.25 ms | 597.02 ms | 159.23 ms |
| 100,000 | Stock then candidate | 760.40 ms | 593.26 ms | 167.14 ms |

The largest mirrored stock-only difference was 1.38 ms at 14,988 emitters and 8.06 ms at 100,000 emitters. All candidate comparisons exceeded the corresponding drift. The 100,000-emitter gains varied substantially across pairs. The quiet guard recorded zero taint. [Measured receipt](D:/Blendity-agent-scratch/0711-light-tree-direct-linux/clock-direct-a/receipt.json) · [Guard](D:/Blendity-agent-scratch/0711-light-tree-direct-linux/clock-direct-a/window.log)

## Output checks

All eight ordered emitter inputs passed within-flavor byte comparisons on GCC and both accepted MSVC Release configurations. The comparisons cover the flat node words, explicit bounds and cone fields, leaves, chosen emitters and probability bits. The fixed-one actual Camera Preview comparison matched 22 visible checkpoints and all eight drag samples with identical output and pose metadata. [GCC](D:/Blendity-agent-scratch/0711-light-tree-direct-linux/exact-a/receipt.json) · [MSVC dependency-free](D:/Blendity-agent-scratch/0711-native-exact/run-r1/dep/exact.json) · [MSVC optional](D:/Blendity-agent-scratch/0711-native-exact/run-r1/opt/exact.json) · [Camera Preview](D:/Blendity-agent-scratch/0711-light-tree-camera/run-exact-a/parity.json)

The stock Rendered Camera Preview profile measured 689.22 ms in actual LightTree rebuilding over seven steady moves. The mirrored Camera measurements below cover the surrounding rendering, sampling and editor frame work. [Stock profile](D:/Blendity-agent-scratch/0666/camera-preview-531/nested-build-0704-v1/run-nested-a/nested-build.json)

The first verified real-drag window saved 154.23 ms of LightTree rebuild time across the seven steady moves (662.03 to 507.80 ms), and 172.14 ms in total frame-body time (2,557.55 to 2,385.41 ms). The three stock bookends varied by 15.20 and 41.00 ms respectively. The candidate still missed all seven 144 FPS deadlines. The independent reverse order below checked repeatability. The original timing parser rejected raw cache-key numbers across isolated processes. Those numbers incorporate material pointers. The successor preserved the lookup and change pattern across all 20 draws and revalidated original ray, geometry, motion, sample, binary and environment evidence. [Forward receipt](D:/Blendity-agent-scratch/0711-camera-timing-v2/f1/forward-recovery.json)

## Mirrored Rendered Camera Preview timing

Each order ran three stock processes and one candidate process under the same two-core, 8 GiB, zero-swap limit. Each process produced the same seven steady edits and seven rebuilds of 14,988 emitters and 29,975 nodes. The table compares the median stock process with the candidate. Values sum milliseconds across the seven steady moves except for full dispatch, which measures the complete gesture. Outer build includes caller packing, tracer construction and rebuild time.

| Scope | Forward stock → candidate | Forward saved | Reverse stock → candidate | Reverse saved |
| --- | ---: | ---: | ---: | ---: |
| Frame body | 2,557.55 → 2,385.41 | 172.14 | 2,538.39 → 2,405.35 | 133.04 |
| Outer build | 687.34 → 531.70 | 155.64 | 673.81 → 536.45 | 137.36 |
| LightTree rebuild | 662.03 → 507.80 | 154.23 | 649.40 → 512.79 | 136.61 |
| Full dispatch | 3,735.18 → 3,545.62 | 189.56 | 3,719.24 → 3,561.35 | 157.89 |

Frame-body savings were 5.2–6.7%, or 19.0–24.6 ms per steady move on average. Stock frame-body spread was 41.00 ms forward and 6.48 ms reverse, and all four scope improvements exceeded their same-order stock spread in both orders. All eight launch scopes peaked below 600 MiB and missed all seven 144 FPS deadlines. The fixed-pixel equality proof and completed Windows Release checks validate output separately from elapsed timing. [Mirrored result](D:/Blendity-agent-scratch/0711-camera-timing-v2/combined-f1-r1.json) · [Reverse quiet guard](D:/Blendity-agent-scratch/0711-camera-timing-v2/r1/window.log)

The ordinary Linux app F12 and Generate Lighting replay passed in a clean Release functional service. Decoded 96 × 72 PNG display pixels, decoded saved RGBE pixels and all exported Bake pages matched stock in both tested modes. Zeroing emission changed all 16 sampled receiver pixels in each F12 arm. Turning the Bake light tree off changed 3,210 irradiance texels in each arm while preserving the layout. Public F12 used the default-enabled tree. The original eight app invocations produced matching exports and stopped at receipt serialization. A corrected variable name and checksum-manifest formatting allowed a fresh run to complete. [Functional receipt](D:/Blendity-agent-scratch/0711-light-tree-functional-v2/run-a/verified.json) · [Fixture scope](D:/Blendity-agent-scratch/0711-light-tree-functional-v2/RUN.md)
