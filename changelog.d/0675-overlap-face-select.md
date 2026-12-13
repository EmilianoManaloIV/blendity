## 2026-12-03 (round 675): Preserve Select Overlaps results from Face Mode

**Asked:** Select the actual overlap endpoints when Select Overlaps starts in Face Mode.

**Fixed (task 0675, ADR 0040)**

- Switch to Vertex Mode before installing the exact overlap selection. Preserve the shorter-edge rule and the reported count.

**Checked:** Stock WSL fails the expected selection assertion. The candidate passed 70 focused and 32,989 modeling checks on WSL and dependency-free Windows. The checks include the real panel button, an empty result, and a pending automatic check. WSL passed 4,447 editor checks and dependency-free Windows passed 4,469. On the combined stack, Windows with optional libraries and Linux passed both focused groups and their modeling and editor suites. The paired editor stress runs reported no crashes, stale pictures, or missed changes.

<!-- README -->
after: **sculpt** with brushes, DynaMesh and Dyntopo.
Select Overlaps in Face Mode switches to Vertex Mode and selects the reported endpoints (round 675).

<!-- docs/USABILITY.md -->
after: | Only text and number fields could take the keyboard:
| Select Overlaps in Face Mode could keep the vertices of the previously selected faces. (round 675) | Select Overlaps switches modes first and then applies the exact current results. |
