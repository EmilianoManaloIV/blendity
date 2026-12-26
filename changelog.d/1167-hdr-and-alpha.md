## 2026-12-25 (round 1167): Preserve linear lighting and alpha

**Asked:** Keep the full range of lighting bakes on compatible copies.

**Added (task 1167, ADR 0226)**
- Write linear RGBA32F directly to a ZIP-compressed OpenEXR stream when both ends support it. Explain unavailable formats without converting highlights to display colors.

**Checked:** Direct EXR channel and compression checks, negative values, highlights beyond half precision, fractional alpha and unavailable destinations in a126_codec_exr_tests.cpp.
