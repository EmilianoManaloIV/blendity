## 2026-12-20 (round 881): Recheck studio comparison inputs and frame evidence

**Asked:** Separate first use from repeats and detect incomplete or mismatched comparisons.

**Changed (task 0881)**
- Studio comparisons verify the project manifest, scene, OBJ, hardware and raw route logs. Receipts identify the CPU path and synchronous frame completion. Reports list unmeasured paths.

**Checked:** 12 offline Python tests passed with simulated collection and invalid receipts. No native stress or timing run for this tooling change.

<!-- tools/README.md -->
after: | `perf_suite.py` | The performance suite in one command
| `studio_pairs.py` | Audit a retained CPU comparison including first and warm opens. Feedback and usable frame share the synchronous headless return boundary. Keep all scratch inputs and logs. | `py -B tools/studio_pairs.py <root> audit` |
