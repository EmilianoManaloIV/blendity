## 2026-12-25 (round 1242): Common editor controls

**Asked:** Use consistent compact actions across materials, lighting, baking, Live Link, Git, Inspector, notifications and dialogs.

**Changed**
- Common controls dispatch stable IDs on activation. Hover and keyboard focus show help, and Show details expands it inline.
- Critical actions and unavailable reasons are readable in the panel. Disabled actions decline mouse and keyboard activation.

**Checked:** Clang C++17 on Windows, 335 checks across 1236, 1237 and 1242 with the proposed UI patch. Joined drawing and operation checks across the eight editor surfaces are pending.

<!-- README -->
after: 5. Under **Guidance and spacing**, try **Brief tooltips**
Hover or focus a compact action for help. Show details opens its explanation in the panel.

<!-- docs/USABILITY.md -->
after: | An F9 panel taller than the Scene view
| Explanations can crowd the frequently used actions. (round 1242) | Compact controls offer tooltip and inline help, with visible reasons for critical states. |

<!-- docs/ARCHITECTURE.md -->
after: | `editor/ui.*`
| `editor/artist126/interface/a126_interface_panel.*` | Shared Compact panel rendering with native editor input, inline help and stable action dispatch | — | — |
