## 2026-12-25 (round 1171): Reuse identical texture copies

**Asked:** Share conversion settings across render output, export, baking and Live Link.

**Changed (task 1171, ADR 0226)**
- Reuse successful copies when every pixel, dimension and setting matches. Keep up to eight copies within a 32 MiB input and output budget. Larger conversions bypass the cache. Keep source data intact.

**Checked:** Content, dimensions, settings, unchanged source hashes, concurrent reuse and packed canvas conversion in a126_codec_tests.cpp. Joined editor and receiver checks remain with the Hub.
