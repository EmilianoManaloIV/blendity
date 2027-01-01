## 2026-12-31 (round 1698): Quoted Sequencer names

**Fixed** Sequencer commands now accept double quotes around clip names with spaces when renaming, retiming and removing clips.

**Checked** Rename, speed and removal passed on Full, Lite and Linux alongside existing Sequencer tests.

<!-- README -->
after: - **Animation and Sequencer** show the frame above the tracks. Hover there to check the clip or sequence before editing.
  Use double quotes around clip names with spaces in Sequencer commands (round 1698).

<!-- docs/USABILITY.md -->
append:
| A quoted Sequencer clip name worked on add but failed on speed. (round 1698) | Fixed | The same quoting works across Sequencer actions. |
