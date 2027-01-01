## 2026-12-28 (round 1522): Review local commits and retry a push

**Asked:** Show the staged files and author before committing and keep a failed push recoverable.

**Changed (task 1522, ADR 0169)**
- Review the author, branch and message with the selected files. Keep merge completion on the full index.
- Confirm the push account, destination and committed revision separately. A retry prepares a fresh confirmation and keeps the local commit.
- Check that the active scene is ready before pausing collaboration to stage reviewed components.

**Checked:** Static review and fragment validation. Scratch Git and editor runs await the coordinated build. No geometry changes.

<!-- README -->
replace: Review staged paths before committing. A separate push sends committed history to the displayed remote.
with: Review staged paths and the author before committing locally. Confirm the account and branch separately to push or retry.

<!-- docs/USABILITY.md -->
after: | Live output, shared edits and Git publication have different destinations.
| A failed push left artists unsure whether to commit again. | Keep the local commit and review the account, branch and destination again with Retry push (task 1522). |
