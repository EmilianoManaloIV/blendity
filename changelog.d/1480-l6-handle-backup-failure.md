## 2026-12-28 (round 1480): Keep a linked mesh safe when its backup fails

**Asked:** Keep unrelated updates moving by default and let each project choose how to handle failed mesh backups.

**Added (task 1480)**
- The Live Link history queue retains the original snapshot and warns on failure. The next worker tick retries the affected backup. Projects can also ask for a decision on that edit or hold the entire batch until storage recovers.
- An explicit replacement applies once. A newer edit, cancellation or a change away from the prompt policy invalidates the choice.

**Checked:** Added six history_failure cases including a 200-object batch and a scratch cache recovery. Joined execution and native integration remain pending.

<!-- docs/ARCHITECTURE.md -->
after: | `core/jobs.*`
| `core/history_failure.*` | Preflight mesh backups per project and release eligible updates on each worker tick (round 1480) | Blendity Live Link | Project backup policy |
