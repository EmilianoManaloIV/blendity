## 2026-12-26 (round 1168): Filter transfer copies by texture role

**Asked** Keep transparent edges, material channels, normals and HDR data through resizing.

**Changed**
- Downsampling weighs source pixels by area. It filters sRGB color in linear light, applies alpha coverage to visible color, averages data channels independently and renormalizes resized normals.

**Checked** The five image rounds passed 159 focused checks in 14 tests on Windows with Clang. Joined editor verification remains open.

<!-- docs/ARCHITECTURE.md -->
after: | `image` | codecs, mipmapped textures
| `image::resize` | Role-aware box filtering for texture transfer copies (round 1168) | image |
