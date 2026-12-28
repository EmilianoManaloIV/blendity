## 2026-12-22 (round 1097): Return selected Unity edits for review

**Asked:** Capture scoped Unity edits and preserve local overrides.

**Changed (task 1097, ADR 0178 and 0183)**
- Added opt-in selected transforms and explicit batches for managed parent, light, perspective camera, temporary material color, small compatible mesh and box collider changes. The adapter needs a sender that supplies field revisions and supports those proposals.
- Stage selected offline edits from Tools/Blendity before reconnecting. Retry in the connected window within the same editor session. Already transmitted batches require the original peer identity.

**Checked:** PowerShell CPU fixture with Unity doubles. Joined sender, Unity prefab, Undo and full suites remain with Hub.
