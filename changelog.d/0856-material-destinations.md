## 2026-12-20 (round 856): UV tools and material assignment

**Asked:** Make assignment destinations clear and check UV, material and close-up texture workflows.

**Changed (task 0856)**
- Materials and Textures show Slot 0 before assignment. A texture applied to an empty first slot or a shared material preserves the other slots. Loading surface images leaves emission links alone. Reassigning a texture moves or clears its automatic emission link. Custom emission maps and non-default strengths survive assignment and layer edits.
- UV tools explain when a mesh or Edit Mode is required. Hover over a clipped online catalog error to read it.

**Checked:** Focused cases cover UV seams and packing, assignment and Undo, offline and simulated online replies, and live Brick normals. The Brick shortcut preserved pixels but missed the speed criterion and was removed. See task 0856 for verification status.

<!-- README -->
after:   Recreated materials can be assigned at the original path immediately after they are saved (round 671).
  Materials and Textures identify [Slot 0 before assignment](docs/guides/online-materials.md).

<!-- docs/USABILITY.md -->
after: | The render image panned with the middle button only
| A selection assignment could hide its destination and a texture could replace other slots. | Materials and Textures show Slot 0. Other slots keep their material even when the first slot was empty or shared (task 0856). |

<!-- docs/PERFORMANCE.md -->
after: # Performance, limits and efficiencies
[Brick close-up experiment](tasks/0856-material-destinations.md#result-and-decision) records an unsuccessful height sampling change and a separate renderer motion comparison. The shipped rendering path is unchanged.
