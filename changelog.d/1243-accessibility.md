## 2026-12-25 (round 1243): Artist panel accessibility

**Asked:** Verify keyboard and pointer access in both modes, five themes, narrow panels and high DPI.

**Changed**
- Artist panels reuse native keyboard focus, wrap explanatory text at panel width, and expose complete elided labels through help.
- The panel palette checks text and focus contrast while retaining each theme's colors where they meet the thresholds.

**Checked:** Windows CPU tests with the proposed shared focus fix passed 1638 checks including 40 UI combinations. Joined DPI, themes and downstream editor routes are pending.

<!-- README -->
after: 5. Under **Guidance and spacing**, try **Brief tooltips**
Use F6 and Tab to reach artist panel actions. Focused actions display their full label and help.

<!-- docs/USABILITY.md -->
after: | An F9 panel taller than the Scene view
| A narrow panel can shorten an action caption. (round 1243) | Hover or focus an action for the full caption, and use Show details to read wrapped explanations. |

<!-- docs/ARCHITECTURE.md -->
after: | `editor/ui.*`
| `editor/artist126/interface/a126_interface_access.*` | Scoped contrast checks for shared artist controls and panels | — | — |
