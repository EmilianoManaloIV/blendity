## 2026-12-25 (round 1237): Workspace control layouts

**Asked:** Let artists pin, hide, reorder and restore panel controls, and keep layouts across restarts.

**Changed**
- Local preferences use stable workspace, panel and control keys. Layout reset applies to the current panel.
- Layout values carry a version and terminator. Missing legacy data selects defaults. Invalid payloads preserve the active layout.

**Checked:** Clang C++17 on Windows, 335 checks across 1236, 1237 and 1242 with the proposed UI patch. Joined settings round trip and restart are pending.

<!-- README -->
after: 5. Under **Guidance and spacing**, try **Brief tooltips**
Use Customize to pin, hide or reorder a workspace panel's controls. Restore defaults resets that panel.

<!-- docs/USABILITY.md -->
after: | An F9 panel taller than the Scene view
| Artists need different action orders in different workspaces. (round 1237) | Customize saves a panel's pins, visibility and order in its workspace. Restore defaults resets the panel. |

<!-- docs/ARCHITECTURE.md -->
after: | `editor/ui.*`
| `editor/artist126/interface/a126_interface_workspace.*` | Versioned local customization scoped by workspace and panel | — | — |
