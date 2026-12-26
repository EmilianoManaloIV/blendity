## 2026-12-26 (round 1395): Keep Unity destruction IDs at native width

**Asked:** Support Unity EntityId while retaining older editor behavior.

**Changed (task 1395)**
- Match hierarchy destruction to the registered owner using the native key and preserve numeric IDs in paired evidence.

**Checked:** Receiver and paired probe compiled offline against 2022.3 and 6000.6 references. All 16 paired offline tests passed. The separate room harness still uses obsolete APIs on 6000.6.
