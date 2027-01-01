## 2026-12-28 (round 1493): Check image copies before replacing an asset

**Asked:** Warn when the selected format or receiver would lose alpha, HDR range or precision.

**Added (task 1493, ADR 0226)**
- Check PNG effort, JPEG quality and ZIP FLOAT EXR against the current connection and available encoders. Keep the previous asset when approval is missing or the receiver cannot accept the copy.
- Distinguish 8-bit quantization from clipping of negative values and bright highlights. Leave data maps out of JPEG and preserve packed alpha.
- Live Link asks before sending a lossy texture. Send this copy approves only the displayed final image for that receiver. Keep previous texture discards the pending copy.
- A PNG receiver can review an HDR texture converted to PNG. Automatic EXR and shared-map restrictions show the reason when a transfer is held.

**Checked:** The paired worker test validates preview dimensions and pairs each preview with its final session and revision before checking import settings. Clang C++17 syntax checks passed for the implementation and five focused tests. Full and Lite execution awaits the joined build.

<!-- docs/ARCHITECTURE.md -->
after: | Keymaps and shortcuts
| Image export permissions and loss confirmation | `image/export_support.h`, `image/export_support.cpp` | `export_support` (round 1493) |
