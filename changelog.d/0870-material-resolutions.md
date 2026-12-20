## 2026-12-20 (round 870): Choose a native texture size

**Asked:** Show dimensions, resolution and download size before saving textures.

**Changed (task 0870, ADR 0195)**
- Materials > Online lists supported native PNG sizes within transfer and memory limits. Saved credit records exact image dimensions and color roles. A mismatched map set fails before import.
- Grayscale and RGB PNG images keep their transparent color when saved offline.

**Checked:** See task 0870 for offline fixture coverage and joined verification status.

<!-- docs/USABILITY.md -->
after: | The render image panned with the middle button only
| A material could only be downloaded at one resolution. | Choose an offered native resolution and inspect transfer size before saving a fresh copy (task 0870). |
