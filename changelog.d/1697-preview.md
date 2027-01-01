## 2026-12-31 (round 1697): Preserve saved poses during Preview

**Fixed** Sequencer Preview could mark a saved scene as changed. Starting Live Link during Animation or Sequencer Preview could send the temporary pose to a new client. Scrubbing now preserves the scene's saved status. Live Link reads the saved pose while either preview is active.

**Checked** Windows Full, Lite and WSL Linux passed the focused Animation, Sequencer and loopback Live Link tests. The receiving client saw saved X=2 mirrored to -2 while the editor displayed X=3.

<!-- README -->
after: - **Animation and Sequencer** show the frame above the tracks. Hover there to check the clip or sequence before editing.
  Scrub in Sequencer Preview while Live Link sends the last saved pose (round 1697).

<!-- docs/USABILITY.md -->
append:
| Sequencer Preview left an unsaved star and a new Live Link connection could show the preview pose. (round 1697) | Fixed | Preview preserves the saved status and the first connection uses the saved pose. |
