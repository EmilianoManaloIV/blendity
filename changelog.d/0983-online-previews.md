## 2026-12-22 (round 983): Preview online materials and images before inspection

**Asked** Make Poly Haven and Openverse previews work in the online catalog.

**Changed (task 0983)**
- Show available thumbnails above the title and Source Page. A missing preview still leaves the source and eligible file checks accessible.
- A failed or canceled search keeps the previous results and scroll position. New pages open at the top.

**Checked** Offline grid and page-state regressions cover result identity, clipping and refresh behavior.

<!-- README -->
after:   [Choose a material provider](docs/guides/online-materials.md)
  Preview available thumbnails and open Source Page to check the original before downloading.

<!-- docs/USABILITY.md -->
after: | Material searches only offered one provider.
| Poly Haven and Openverse cards showed text in place of previews. | Available thumbnails appear above the title and Source Page. A failed search keeps the previous page (task 0983). |
