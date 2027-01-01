## 2026-12-31 (round 1714): Keep mesh history usable in deep Windows folders

**Fixed** Live Link now uses extended Windows paths for mesh snapshots and frozen revisions after validating the cache directory. This lets Windows open the full hash filenames in nested project and preferences folders.

**Checked** Added a regression for a binary backup beyond 260 characters, including reopening, verifying the hash and expiring the last copy. The existing damaged-blob tests use native paths so they can still exercise recovery in deep folders. Windows Full and Lite each passed 4,979 checks at the CI path length. Both paired delivery cases passed 45 checks on Full. After independent review, a separate index retention assertion passed in the 60-check Full group and 4,980-check Linux run.

<!-- docs/ARCHITECTURE.md -->
after: | `core/link_history.*` | Verified mesh history with shared payloads
| `history_cache_path` (`core/link_history_path.h`) | Resolve and validate the mesh history directory before using native Windows paths for long filenames | Mesh backups and frozen revisions | Task 1714 |

<!-- docs/USABILITY.md -->
after: | A bridge update could overwrite project edits.
| Deep Windows folders could prevent Live Link from saving a mesh backup. | Mesh history opens the full backup and frozen revision paths after validating the cache directory (task 1714). |
