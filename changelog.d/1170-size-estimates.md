## 2026-12-26 (round 1170): Calculate texture costs for each destination

**Asked** Show file size, transfer bytes and an estimated GPU footprint separately.

**Changed**
- GPU estimates account for whole compression blocks and each mip level. File and transfer byte counts come from the caller.

**Checked** The five image rounds passed 159 focused checks in 14 tests on Windows with Clang. Joined editor verification remains open. A measured import per destination belongs to joined acceptance.

<!-- docs/ARCHITECTURE.md -->
after: | `image` | codecs, mipmapped textures
| `image::estimate` | Separate measured file and transfer bytes from the estimated GPU footprint (round 1170) | image |
