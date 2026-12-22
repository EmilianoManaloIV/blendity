## 2026-12-21 (round 922): Faster sampling on painted surfaces

**Asked** Reduce shading time during live paint strokes while keeping the preview current.

**Changed** Interior samples read adjacent 8-bit pixels directly. Four identical pixels need only one colour conversion. Each sample reads the current image, including edits to alpha.

**Checked** Compared filters, seams, wrap modes and single-channel edits against direct sampling. The 100k-face stroke matched all 42 reference frames and shading took less time in all four paired runs.
