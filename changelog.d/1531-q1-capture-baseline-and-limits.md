## 2026-12-28 (round 1531): Compare room measurements on fixed hardware

**Asked:** Record startup, idle memory, mesh updates, wire bytes, cache growth and asset counts under agreed conditions.

**Added (task 1531)**
- A read-only room report checks the frozen editor and room, five launches and ten edits per launch against a supplied comparison plan. It retains per-run observations and lists exceeded ceilings.

- A paired driver launches the stock editor on fresh room copies, samples the idle working set and records ten serial edits through native adapter hooks.

- Blender compares the verified embedded catalog index length in UTF-8 bytes. The other receivers compare recovery files on disk.

**Checked:** Offline Python tests on Windows cover both Blender pins, raw evidence replay and the unchanged growth ceiling. Live results await an isolated reservation.

<!-- tools/README.md -->
append:
### Room performance comparison (round 1531)

Run `py -B tools/verification/budgets127.py PLAN.json RUNS.json` on the captures described in
[task 1531](../docs/tasks/1531-q1-capture-baseline-and-limits.md). Use `--baseline-only` to check the initial five launches separately.
