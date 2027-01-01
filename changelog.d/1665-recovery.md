## 2026-12-31 (round 1665): Finish queued transfers after backup recovery

**Fixed** Live Link now finishes queued transfers from the last saved revision after a failed backup recovers. Previously a 200-wall save could stop at 64 updated walls. Unsaved changes remain local.
**Checked** Exercise paused delivery, repair, changed geometry for 200 walls and an updated level of detail in continuous and save-only modes. Allow for the backup worker's real-time retry delay.

<!-- README -->
append:
After a backup interruption, Live Link retries outstanding transfers against the last saved scene.

<!-- docs/USABILITY.md -->
append:
| Large saved batches could leave stale walls after backup recovery | Fixed | Retry queued updates without another save. |
