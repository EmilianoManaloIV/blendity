## 2026-12-22 (round 1023): Edit volume groups and shared presets

**Asked:** Let level designers tune several groups together, preview overrides and see which target needs a local mapping.

**Changed (task 1023, ADR 0204)**
- Open the Volume Groups Inspector and use Edit together to adjust one setting across a selection. Add members by ID or remove them from the group.
- Create a preset by purpose or attach an existing one from Profile library. Preview the active group's effective fields and target eligibility without firing actions. Edit local parameters, reset overrides, or explicitly enter shared editing to change the preset and mapping key for all users.

**Checked:** Focused tests cover mixed values, locked and missing groups, membership, missing presets, target eligibility, shared confirmation, cooldown and reset. Joined editor interaction and Undo verification belong to the Hub.
