## 2026-12-25 (round 1215): Default to eligible changes for an artist commit

**Asked:** Include eligible changes by default and let artists exclude files while preserving any staged selection.

**Changed (task 1215, ADR 0169)**
- Select working-tree changes only when no manual staging exists. Keep partial staged versions, ignore temporary project data and preserve explicit exclusions.

**Checked:** Added selection tests for partial staging, exclusions, conflicts and ignored or temporary files. Joined verification pending.

<!-- README -->
after: - **Version Control**
  Artist commits preview eligible changes and honor staged selections.
