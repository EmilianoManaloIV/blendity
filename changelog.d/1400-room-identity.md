## 2026-12-26 (round 1400): Preserve object IDs in Unity room checks

**Asked:** Fix the obsolete Unity calls in the staged room probes.

**Changed (task 1400)**
- Record full Unity entity IDs in linked items, scene inventories and stair history. Reject invalid IDs in live and reopened evidence.

**Checked:** Both room probes compiled offline against Unity 2022.3.22f1 and 6000.6.7f1. Native serialization remains unverified.
