## 2026-12-26 (round 1164): Inspect texture data before transfer

**Asked** Detect color space, precision, transparency, packed channels and HDR.

**Changed**
- The transfer inspector checks decoded RGBA storage and reports how the material uses the alpha channel.

**Checked** The five image rounds passed 159 focused checks in 14 tests on Windows with Clang. Joined editor verification remains open.

<!-- docs/ARCHITECTURE.md -->
after: | `image` | codecs, mipmapped textures
| `image::inspect` | Decoded texture role, channel meaning, storage precision and input validation (round 1164) | image |
