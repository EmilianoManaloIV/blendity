## 2026-12-26 (round 1359): Keep lighting counts in view

**Asked:** Keep the Lighting summary readable in a short pane and make editor actions easier to understand.

**Changed (task 1359)**
- Moved bake counts directly below the update mode, added help for Add Reflection Probe and registered disabled button reasons before hover.
- Matched GitHub repository and activity button capitalization across the window, Learn and click tests.

**Checked:** Both HCI wording audits passed with zero findings. Joined editor interaction tests remain with Hub. No geometry changes require stress testing.

<!-- README -->
after: The Lighting window shows the active update mode first and reveals the full bake counts on hover.
  Bake counts sit directly below the mode so they stay visible in short panes (round 1359).

<!-- docs/USABILITY.md -->
after: | Live Link took four manual steps each session
| Output paths and bake messages pushed counts out of short Lighting panes. | The counts follow the update mode and show the full summary on hover (task 1359). |
