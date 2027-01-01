## 2026-12-28 (round 1465): Common controls for narrow panels

**Asked:** Give 1.2.7 panels consistent keyboard controls and a safe way to review a conflict.

**Added (task 1465, ADR 0145)**
- Shared IMGUI rows wrap status and progress, edit a search, request Undo and present a preview with Keep current first. Replace requires a separate choice and an available preview.

- Projects uses shared search and progress. Settings can undo the last local profile change. Live Link shows progress and defaults to keeping the installed bridge during conflict review.

**Checked:** Hub keyboard, dismissal, replacement and stale profile tests await execution. Five common controls tests cover panel switches at the same revision, including a 300 px canvas at 200% scaling. Execution awaits the coordinated build. No geometry changes or stress measurements.

<!-- README -->
after: [Blendity Hub](docs/guides/projects.md) lists pinned projects
  Undo the last saved Settings choice or review a bridge replacement before applying it.

<!-- docs/USABILITY.md -->
after: | Live Link took four manual steps each session
| Replacing an edited bridge needed a clearer cancellation path. | Review conflict starts on Keep current. Escape dismisses the review without changing files (task 1465). |

<!-- docs/ARCHITECTURE.md -->
after: | `editor/ui.*`
| `editor/common_controls.*` | Shared status, search, progress, undo and conflict rows using toolkit focus | `editors/interface` | IMGUI (round 1465) |
