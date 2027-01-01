## 2026-12-31 (round 1679): Retire a wrapped graphic after UV projection

**Fixed** A saved conversion to UV Texture could leave the previous mesh overlay visible in Unity. The paired inventory now distinguishes applied projections from ordinary missing objects. Unity hides a matching, unchanged linked overlay and retains its assets for switching back.

**Checked** See task 1679 for the saved scene and Unity regression cases.

<!-- README -->
after:   Bend individual Blockout pieces along a path with the Curve modifier.
  Switch a linked decal to UV Texture without leaving its previous wrapped graphic visible in Unity.

<!-- docs/USABILITY.md -->
append:
| A wrapped decal could remain visible over its projected texture. (round 1679) | Fixed | A saved projection retires the matching managed renderer while edited and unrecognized objects stay protected. |
