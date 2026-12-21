## 2026-12-20 (round 892): Long paint strokes keep every dab

**Asked:** Separate first-dab feedback from the finished material and preserve stroke results.

**Changed (task 0892)**
- Paint allocates snapshot storage when Smudge or Blend needs it. Edge padding uses one scratch mask and limits later scans to the range reached by the preceding pass.
- Long strokes now keep dab 255, refresh Smudge snapshots and follow turns when the dab counter wraps.
- The sculpt and paint survey checks preview and committed texture separately and exercises vertex colour and Sketch pen strokes.

- The grain command accepts a spaced image path with an optional scale, keeps the previous brush on a failed load and accepts uppercase OFF.

**Checked:** Full and reduced Windows, reduced Linux and a sanitizer build passed all 24 brush assertions. Full Windows also passed 12 padding checks. Joined benchmarks remain open.
