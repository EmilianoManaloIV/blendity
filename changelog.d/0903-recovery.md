## 2026-12-20 (round 0903): Project recovery history

**Asked** Keep the last valid checkpoint available during repeated autosaves.

**Changed (task 0903)**
- Ignore empty snapshots when listing and pruning recovery history. Compare same-size checkpoints in 64 KiB blocks, including the final partial block.

**Checked** 29 checks per Windows configuration passed for repeated binary data, a final-byte edit, stale history and blocked storage. Linux and timing remain pending.
