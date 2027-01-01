## 2026-12-31 (round 1656): Check Save As after the lighting write completes

**Fixed** The asynchronous Save As test waits for the live path to change. It checks the requested scene path and its own nonempty lighting data.
**Checked** The desktop Lighting panel reported one 512-pixel lightmap after saving GalleryDome as DomeBaked. Both HDR maps and reflection data existed in the new folder.
