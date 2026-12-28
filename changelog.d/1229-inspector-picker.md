## 2026-12-25 (round 1229): Optional components in Add Component

**Asked:** Make optional Inspector components easy to find and offer presets tailored to the object.

**Changed**
- Added searchable Physics Door and Auto Colliders choices with selection-based suggestions.
- Physics Door fits a Box Collider and adds a kinematic Rigidbody with gravity turned off. Auto Colliders opens the existing preview and Apply controls.
- Preserved the legacy Retro Console Filter alias for camera filter stacks.

**Checked:** Windows Clang C++17 syntax for the picker and its focused tests. Joined Inspector, Undo and runtime checks remain pending.

<!-- README -->
after: [Find Inspector properties](docs/tasks/0851-inspector-fields.md#using-the-inspector)
Search Add Component for the Physics Door preset or Auto Colliders setup.

<!-- docs/USABILITY.md -->
after: | Finding one folded object field or resetting it without resetting the component was difficult.
| Optional collision tools can crowd the Inspector. | Search Add Component for Physics Door or Auto Colliders setup. |

<!-- docs/ARCHITECTURE.md -->
after: | `draw_inspector` | Component editing
| `artist126::components::check_choice` and `apply_choice` | Add Component registry, fitted door preset and compatibility checks | `src/editor/artist126/components/a126_components_picker.cpp` | Inspector |
