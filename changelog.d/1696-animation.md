## 2026-12-31 (round 1696): Keep saved status during animation Preview

**Fixed** Scrubbing a clip and returning to the original pose could leave an unsaved star. Preview now redraws the pose without changing the saved status. Inserting and recording keys still mark the scene as changed.

**Checked** Windows Full, Lite and WSL Linux passed the focused Animation, Sequencer and loopback Live Link tests. The receiving client saw saved X=2 mirrored to -2 while the editor displayed X=3.

<!-- README -->
after: - **Animation and Sequencer** show the frame above the tracks. Hover there to check the clip or sequence before editing.
  Scrub in Animation Preview without marking the scene as changed (round 1696).

<!-- docs/USABILITY.md -->
append:
| Animation Preview left an unsaved star after the pose was restored. (round 1696) | Fixed | Scrubbing preserves the saved status. Edits and recorded keys still count. |
