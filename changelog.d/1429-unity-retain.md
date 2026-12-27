## 2026-12-26 (round 1429): Keep an original Unity mesh when cleanup is blocked

**Asked:** Resume interrupted recovery without risking unknown references.

**Fixed (task 1429)**
- Keep original mesh pins a verified, unchanged original when usage checks block deletion. The paired trial distinguishes this outcome from removal and restore.

**Checked:** Paired Unity and recovery storage controls passed, along with reference compilation for Unity 2022 and 6. Native restart awaits Hub verification. Geometry stress does not apply.

<!-- README -->
after: Unity saves linked meshes under `Assets/Blendity Live Link/Meshes/`.
  If cleanup is blocked after packaging, choose **Keep original mesh** to protect the unchanged Unity mesh from future paired writes.
