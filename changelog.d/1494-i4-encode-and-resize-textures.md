## 2026-12-28 (round 1494): Resize and encode texture copies

**Asked:** Apply resolved texture settings without changing source pixels.

**Added (task 1494, ADR 0226)**
- Resolve original, automatic and custom long-edge limits before encoding. Filter color in linear light, preserve coverage and normalize reduced normal maps.
- Map compression to PNG effort or JPEG quality. Hold unsupported copies and require approval for losses reported by the image encoder.

**Checked:** Added six known-sample and refusal tests in test_texture_export.cpp. Joined native execution awaits the Hub build slot.

<!-- docs/ARCHITECTURE.md -->
after: | `image/image.*`
| `image/texture_export.*` | `image_export::export_texture` applies resolved texture fields to an immutable bitmap, resizes by role and checks receiver support before encoding (round 1494) | - | Texture copy |
