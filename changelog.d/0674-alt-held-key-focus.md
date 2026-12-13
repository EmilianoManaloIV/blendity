## 2026-12-03 (round 674): Preserve keyboard focus when Alt is released in a chord

**Asked:** Preserve the current focus on Alt release when another key is already held.

**Changed (task 0674)**

- Track held keys as well as new key presses during the Alt gesture. A later Alt-only gesture can still focus the menu.

**Checked:** The focused regression passed on Windows and WSL Linux. The dependency-free Windows build passed 2,217 HCI and 4,468 editor checks. The Windows build with optional libraries passed 2,220 HCI and 4,481 editor checks. WSL Linux passed 2,215 HCI and 4,447 editor checks.

<!-- README -->
after: **Ctrl+P** plays, and **Ctrl+K** finds any command by name.
Press and release **Alt** by itself to focus the menu bar. Alt chords preserve the current keyboard focus.

<!-- docs/USABILITY.md -->
after: | Only text and number fields could take the keyboard:
| Releasing Alt while another key was already held could unexpectedly focus the menu bar. (round 674) | An Alt-only gesture focuses the menu bar. A chord preserves the current focus. |
