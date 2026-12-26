## 2026-12-26 (round 1379): Restore Unity capture script metadata

**Asked:** Unblock joined Live Link packaging for 1.2.5.

**Fixed (task 1379)**
- Regenerated the Unity metadata for FrozenDisplay, MansionCapture and MansionTransaction so both Unity installers use the package's stable script GUIDs.

**Checked:** The generator reported no remaining differences. Four bridge package tests passed and two joined runs produced five byte-identical archives each. No geometry stress applies.
