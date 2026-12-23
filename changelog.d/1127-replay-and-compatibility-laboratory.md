## 2026-12-23 (round 1127): Replay mixed Live Link versions offline

**Asked:** Exercise legacy compatibility, chunking, interrupted transfers and late pages.

**Changed (task 1127, ADR 0055)**
- Export reference peer pairs and damaged captures and compare recordings through the Blender stream reader.

**Checked:** CPU fixtures only. Joined engine verification remains with Hub.

<!-- tools/README.md -->
append:
## Live Link replay

- Run python -B tools/ll125/replay/test_lab.py for offline compatibility and recovery probes.
