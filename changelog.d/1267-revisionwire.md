## 2026-12-26 (round 1267): Keep Live Link revisions ordered across reconnects

**Asked:** Keep temporary edits separate from exact releases when a compatible receiver is connected.

**Changed (task 1267)**
- Reserve persistent revision ranges for saved, identified scenes. Check the active branch and destination session before delivery. Use the source object and material channel to identify texture edits. Existing bridges keep their legacy capabilities.

**Checked:** Focused sender storage and routing checks. Live receiver verification remains with the integration run.
