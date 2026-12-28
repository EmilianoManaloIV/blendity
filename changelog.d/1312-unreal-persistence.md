## 2026-12-25 (round 1312): Check the Unreal room after saving and reopening

**Asked:** Verify whether the room survives an editor restart without a sender.

**Added (task 1312)**
- The disposable Unreal trial can save its final level, reopen it offline and check owner identity, staircase removal, geometry, UVs and material bindings against the live trial and source.

**Checked:** All 23 Unreal and 14 shared room offline controls passed. The Hub retains Unreal build and live verification. No product stress workload.

<!-- tools/README.md -->
append:
The [Unreal room trial](artist126/hub/room_unreal/README.md) also supports an opt-in saved-level check in a separate offline editor (round 1312).
