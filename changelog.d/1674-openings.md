## 2026-12-31 (round 1674): Keep edited parts when disabling a Blockout opening

**Fixed** Disabling a styled door or window could delete its leaves and repeated parts. Re-enabling the opening now restores the same objects, including their names, physics and modifiers. Parts already inactive stay inactive.

**Checked** The 1674 tests cover the Inspector toggle, reopening a disabled door, deletion and detachment, repeated window parts and the Glass switch. Build results are tracked in task 1674.

<!-- README -->
after:   Bend individual Blockout pieces along a path with the Curve modifier.
  Disable a styled opening and restore its edited leaves, frames and glass when you enable it again.

<!-- docs/USABILITY.md -->
append:
| Disabling a Blockout opening could discard a leaf's physics and the modifiers on repeated parts. (round 1674) | Fixed | Enabled now hides the parts temporarily and restores their prior active states. |
