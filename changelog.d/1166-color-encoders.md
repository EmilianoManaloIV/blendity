## 2026-12-25 (round 1166): Texture copy compression

**Asked:** Keep color copies lossless or trade detail for smaller JPEGs.

**Added (task 1166, ADR 0226)**
- PNG compression levels 0 to 9 and JPEG quality 1 to 100 for opaque color. Data maps omit the display profile. JPEG refuses alpha and data maps.

**Checked:** Gradient with a sharp edge, decoded pixels, byte counts and edge error in a126_codec_color_tests.cpp.

<!-- docs/ARCHITECTURE.md -->
after: | `image/image.*` | PNG (inflate)
| `texture/artist126/a126_codec_convert.h` | In-memory texture copies, validated PNG and JPEG settings, optional ZIP FLOAT EXR and bounded exact reuse (ADR 0226) | Existing image and canvas writers | Render, bake, export and transfer |
