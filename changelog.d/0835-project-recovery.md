## 2026-12-19 (round 835): Project folders and recovery

**Asked:** Save and reopen whole projects and recover edits after a crash.

**Changed (task 0835, ADR 0182)**
- File offers project creation, opening, saving and GitHub setup. Blendity.project keeps the entry scene relative to the folder.
- Projects and Recovery opens unsaved copies from up to 24 rotating ten-minute scene checkpoints.

**Checked:** See task 0835 for the project and recovery checks.

<!-- README -->
after:   Project Git tracks staged and working files and exposes whole-file conflict versions.
  [Project folders and recovery](docs/guides/projects.md) keep the active scene with its assets and offer ten-minute recovery copies.
