## 2026-12-20 (round 853): Console actions and job outcomes

**Asked:** Find remedies after a notification disappears and avoid acting on an old target.

**Changed (task 0853)**
- Open Actions in Console or click the running job's progress bar. Review up to 64 entries in this session. Run an available remedy once. A closed action directs you back to the original control.
- Mesh operations distinguish applied, cancelled, failed and superseded results. Other job endings refer to the Console log for details.

**Checked:** Added editor cases for an expired toast, deferred actions, changed objects, projects and access, bounded history and mesh job outcomes. See task 0853 for runtime status.

<!-- README -->
after:   On two-core systems, heavy automatic overlap checks after large edits wait briefly for the geometry to settle (round 669).
  [Review recent actions and jobs](docs/tasks/0853-console-actions.md#using-console-actions) in Console.

<!-- docs/USABILITY.md -->
after: | Four colour signals for two tab states
| A notification disappeared before its remedy could be used. | Console > Actions keeps recent remedies and job outcomes. Closed actions point back to the original control (task 0853). |
