## 2026-12-25 (round 1280): Preserve manual collider fit history

**Asked:** Make automatic fitting optional on stairs and angled geometry.

**Changed (task 1280)**
- Remember the last fitted dimensions across saves and offer Regenerate for stale manual fits. Wait for an up-to-date mesh before fitting.

**Checked:** Clang syntax checks passed for the controller, scene and World Kit. Full runtime regression checks remain open.
