## 2026-12-26 (round 1165): Resolve texture transfer sizes

**Asked** Offer Original, 256, 512, 1K, 2K, 4K, 8K and Custom subject to destination limits.

**Changed**
- Resolution presets limit the long edge, preserve aspect ratio to the nearest pixel, and retain the original size for smaller textures. Auto fits the destination limit.

**Checked** The five image rounds passed 159 focused checks in 14 tests on Windows with Clang. Joined editor verification remains open.

<!-- docs/ARCHITECTURE.md -->
after: | `image` | codecs, mipmapped textures
| `image::resolve` | Transfer dimensions from a long-edge preset and destination limit (round 1165) | image |
