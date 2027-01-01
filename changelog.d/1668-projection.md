## 2026-12-31 (round 1668): Keep a decal visible when switching projection

**Asked:** Keep a mark on the dome when changing Surface Conforming to Spherical in the Inspector.

**Fixed (task 1668, ADRs 0251 and 0252):** Center the radial projector on its target and aim it through the visible mark, including a wrap frozen after the target moved. Returning to a planar or conforming projection finds the surface along that direction. If the attachment is ambiguous, keep the original projection and ask the artist to pick the surface again.

**Checked:** Added Inspector mouse regressions for two moving targets, a frozen patch, ambiguous attachment, Undo, Redo and same-family placement. Full and Lite each passed 128 checks.

<!-- README -->
after: Keep a planar or conforming decal attached to a moving surface as its mesh deforms (round 1643).
Switch between surface and radial projection in the Inspector while keeping the marked side (round 1668).

<!-- docs/USABILITY.md -->
after: | Undo Paint left the painted pixels visible on the Textures card.
| Changing a conforming decal to Spherical in the Inspector could make the mark disappear. (round 1668) | The projector moves to the target center and aims through the existing mark. |
