## 2026-12-28 (round 1517): Keep commit authorship separate from GitHub push access

**Asked:** Use the signed-in artist's private address while preserving repository author settings and offline work.

**Changed (task 1517, ADR 0169)**
- Resolve missing author fields from the verified GitHub profile and pass them only to the current Git command. Review and commit use the same defaults.
- Check the active viewer and the destination repository's write permission independently of the commit author.
- Use the default GitHub CLI account directory throughout and request the reviewed username when pushing.

**Checked:** Added isolated Git and simulated GitHub tests. Native verification awaits the Hub build slot.

<!-- README -->
after: Project Git tracks staged and working files
A verified GitHub profile supplies missing commit author fields without changing Git settings.

<!-- docs/USABILITY.md -->
after: | Getting Blendity meant building it
| Signing in still left artists entering commit author details. (round 1517) | A verified profile supplies missing fields while keeping the repository's chosen author. |

<!-- docs/ARCHITECTURE.md -->
after: | `project_git::execute`
| `project_git::resolve_author`, `check_push_access` | Resolve local commit defaults and separately check GitHub viewer permission in `src/core/git_author.cpp` | ADR 0169 |
