## 2026-12-25 (round 1230): Review mixed component selections

**Asked:** Show which selected objects support the requested component before applying changes.

**Changed (task 1230)**
- Add Component and Copy to Selected show the compatible objects and why other objects cannot take the component. Confirm to apply to compatible objects in one Undo step, or cancel.
- Confirmation checks the current scene, selection order, lock state, source modifier and compatibility before editing.

**Checked:** Windows Clang C++17 syntax checks for the review module and the three focused test fixtures. Joined Editor and Undo execution pending.

<!-- README -->
after: [Find Inspector properties](docs/tasks/0851-inspector-fields.md#using-the-inspector)
Review compatible objects before adding components or copying modifiers to a mixed selection, then confirm or cancel.

<!-- docs/USABILITY.md -->
after: | The Environment was edited under two headers
| Adding components or copying modifiers to a mixed selection could change objects immediately and leave skipped objects unexplained. | Review the eligible objects and refusal reasons, then apply or cancel in the Inspector (task 1230). |

<!-- docs/ARCHITECTURE.md -->
after: | `draw_inspector`
| `artist126::components::review`, `apply_review` | Compatibility review and revalidation before the Editor records one Undo step (task 1230) | — | — |
