## 2026-12-22 (round 1080): Live Link material extraction and texture baking

**Asked:** Preserve material mapping and adjoining Blockout seams when preparing receiver assets.

**Changed (task 1080, ADRs 0207 and 0215)**
- Added sender-side material snapshots, named image fallbacks and cancellable CPU texture baking with per-channel reuse. Separate contact masks preserve each side’s width.

**Checked:** Clang syntax and CPU fixture arithmetic. Joined native tests and receiver captures await Hub verification.
