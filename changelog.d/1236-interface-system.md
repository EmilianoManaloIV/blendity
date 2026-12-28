## 2026-12-25 (round 1236): Simple and Advanced controls

**Asked:** Give artists compact controls with progressive disclosure and preserve warnings and recovery actions.

**Changed**
- Simple mode starts collapsed, Advanced reveals additional actions, and critical controls remain visible in either mode.
- The shared presentation contract uses stable action IDs and skips disabled rows when locating the next enabled control.

**Checked:** Clang C++17 on Windows, 335 checks across 1236, 1237 and 1242 with the proposed UI patch. Joined mode preference and editor acceptance are pending.

<!-- README -->
after: 5. Under **Guidance and spacing**, try **Brief tooltips**
Switch an artist panel between Simple and Advanced to change the available actions. Important warnings and recovery actions stay visible.

<!-- docs/USABILITY.md -->
after: | An F9 panel taller than the Scene view
| A panel needs room for everyday actions and advanced controls. (round 1236) | Simple starts collapsed. Advanced shows additional controls. Warnings and recovery remain visible in either mode. |

<!-- docs/ARCHITECTURE.md -->
after: | `editor/ui.*`
| `editor/artist126/interface/a126_interface_controls.*` | Stable artist control IDs, mode disclosure and ordered focus policy | — | — |
