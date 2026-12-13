## 2026-12-04 (round 713): Skip out-of-range Toon Point light normalization

**Asked:** Reduce CPU Scene draw time during dense rig editing.

**Changed (task 0713, ADR 0020 and ADR 0118)**

- Reuse the Toon Point light distance for range falloff. Skip direction normalization when the point contributes no light. Preserve the range curves and the order of contributing lights.

**Checked:** GCC and both MSVC Release configurations matched 450 complete planes in 90 direct cases per flavor. The real Scene drag matched all 63 output payloads, pose, camera and Undo. In-range and unlit controls showed no repeatable slowdown outside stock drift. The combined Linux build passed 55,112 checks across lighting, render and editor, and completed the quick editor rendering and responsiveness sections. Windows dependency-free and optional builds passed 55,095 and 55,298 checks, respectively, with matching quick stress coverage.

<!-- docs/PERFORMANCE.md -->
append:
## Round 713 Toon Point falloff

On the two-core, 8 GiB CPU Scene rig drag, median paired frame-body savings were 15.89 ms forward and 14.03 ms reverse across seven steady move samples. The candidate medians were about 148 ms per move. All seven moves in each order still exceeded the 144 FPS frame budget. Output matched exactly, including the transparent Toon cases.
