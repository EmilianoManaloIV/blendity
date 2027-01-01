## 2026-12-31 (round 1653): Read Scene warnings at larger UI scales

**Asked:** Keep the Unity package warning and its remedy readable in a compact Scene view.

**Fixed (task 1653, ADR 0085 F1)**
- Wrap long notices in the space clear of the statistics, orientation gizmo, Adjust Last and Blockout snap buttons.
- Keep the entire notice clickable for Console and retain the separate Fix target when the pane has room.

**Checked:** Added mouse regression cases for the Unity remedy, tablet Fix target, narrow views above Adjust Last and short notices. The Hub will run the joined builds, groups, HCI sweep and native check. Geometry stress is inapplicable.

<!-- README -->
after:   [Review recent actions and jobs](docs/tasks/0853-console-actions.md#using-console-actions) in Console.
  Long Scene warnings wrap around the overlays. Click the message to read the full entry in Console.

<!-- docs/USABILITY.md -->
after: | A refusal ("Paint: select a mesh object first"
| A long warning could cover the Scene statistics and orientation gizmo and cut off the remedy. (round 1653) | Warnings wrap in the available space. Click the message for the full Console entry. |
