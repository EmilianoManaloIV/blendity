## 2026-12-25 (round 1246): Check linked asset safety across receivers

**Asked:** Check asset safety across deletion modes, branch switches, disconnected clients and Recovery.

**Added (task 1246):** A read-only two-scene capture checker for independent and simultaneous receiver runs. It validates inventories, shared scene bindings, staircase retirement, paused branch diffs, Recovery bytes and native metadata across retries and reopening.

**Checked:** 192 synthetic checker observations. Native receiver and joined matrix verification remain pending.

<!-- tools/README.md -->
after: | [Mesh and material capture checker]
| [Asset safety capture checker](artist126/fidelity/assets.md) | Verify scoped inventories, shared references, branch pauses and Recovery across four receivers | `python -B tools/artist126/fidelity/assets.py capture.json` |
