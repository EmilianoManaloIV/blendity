## 2026-12-31 (round 1664): Live Link loads texture profiles before the first save

**Asked:** Check Live Link texture settings during decal testing.

**Fixed (task 1664):** Live Link loads the Hub texture profiles on its first editor tick, even for an unsaved scene. Scene transfers still require a successful save.

**Checked:** Source inspection confirmed that the save-job guard precedes profile loading and the saved-scene check precedes dispatch. Full, Lite and Linux passed Reload Profiles. Linux also passed the save-only two-client check. No geometry stress section applies to this change.

<!-- README -->
after: MikuMikuDance characters; **Live Link** to Blender, Unity, Godot and Unreal.
Live Link loads Hub texture profiles before the first scene save (round 1664).

<!-- docs/USABILITY.md -->
after: | Live output, shared edits and Git publication have different destinations.
| Starting Live Link in an unsaved scene skipped the existing Hub texture profiles. | Live Link loads the profiles at startup. Use Reload Profiles after changing or resetting them (round 1664). |
