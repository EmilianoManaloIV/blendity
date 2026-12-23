# 0990 Preserve shared Blockout doorways in the Architecture fit

- **Status** In review
- **Authority** The Hub assigned the reproduced failure in the two-room Auto Colliders guide.
- **Requirements** B-03, R-09, Q-03
- **Decisions** ADR 0196 and ADR 0204

## Goal

The documented two adjoining 4 by 4 metre rooms with a shared door should accept an Advanced Architecture preview at the default tolerances. Doorway clearance, walls, floor and lintel must survive Apply. Keep the Basic shell safeguard intact. The Hub owns any separate Blockout dispatch through Basic.

## Scope

Correct false openings caused by float storage of adaptive boxes. Preserve real openings and rejection of unrepresentable gaps. Keep the geometry, public controls and collision defaults unchanged.

## Verification

Exercise the guide commands through the editor and test pending and installed collisions at the door and beside it. Use an isolated Blockout kernel and Architecture fit probe, existing opening tests, C++ syntax checks, fragment validation and whitespace checks. The Hub runs joined builds, editor tests and deployment checks.

## Evidence

The isolated WSL probe used blockout::build and ac123::fit with the Architecture defaults and editor work and byte limits. At 234cbc1e the 20-face adjoining rooms with a shared 0.9 by 2.1 metre door, and the 24-face detached rooms, both returned Unresolved at openings. Adaptive boxes store a float centre and full dimensions. Nominally coincident boundaries can differ on reconstruction. The horizontal sweep already uses the contact tolerance. Apply the same 0.000001 m threshold after merging height and depth runs. Keep rejecting actual unrepresentable gaps above tolerance. No public API change.

The repaired dependency-free kernel produced 6 boxes in one room, 9 in adjoining closed rooms, 19 with the door and 12 in detached rooms. All 27 route checks passed across the three two-room cases. Both interiors stayed clear. Passage worked both ways only through the door. The floor, outside wall, lintel and jambs blocked the test capsule. The isolated fit and voids groups passed 330 checks. The editor regression passed a g++ C++17 syntax check. Its pending and installed compound checks still require the Hub run. Fragment and whitespace checks passed.
