## 2026-12-31 (round 1705): Keep Room clicks available and let lessons start fresh

**Fixed** Plain notices no longer take a corner click during Room placement. Repeating the window and door lessons starts a separate Blockout for the new opening.

**Added** Use `blockout draw room new at <x y z> normal <x y z> size <width depth height>` to start a separate Blockout at the specified surface.

**Checked** Reproduced the original missed corner and occupied wall in the Linux tests. Added checks for a click over a warning, a rejected room, independent Blockouts and undo. The combined Room and decal checks passed on Windows Full (688) and Linux (709), including optimized Linux UV arithmetic.

<!-- README -->
after:   [Blendity Hub](docs/guides/projects.md) lists pinned projects, recent folders, available updates and release notes.
  The window and door lessons can start a room in a separate Blockout.

<!-- docs/USABILITY.md -->
after: | Menus and tooltips said Unity's keys
| A warning could intercept an outline corner after restarting the Room tool. | Plain notices leave Room clicks available, and the opening lessons start their own Blockout (task 1705). |
