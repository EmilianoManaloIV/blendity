## 2026-12-26 (round 1396): Replay Blender and Unreal sync after capture

**Asked:** Reject matching journals and raw sidecars that contradict the original stream or applied sync log.

**Fixed (task 1396)** The offline transport verifier now checks every Blender wire prefix against decoded frames and owner IDs. It checks each Unreal receipt against ordered native sync counts, generation, active port and socket closure.

**Checked:** CPU controls cover complete captures and contradictory evidence. Archived Mixed and Freight streams replayed with 23 and 246 owners. Fresh native receipts remain unverified. No geometry stress path changed.
