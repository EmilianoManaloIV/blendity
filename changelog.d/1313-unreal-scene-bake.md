## 2026-12-25 (round 1313): Keep an Unreal scene after disconnecting

**Asked:** Retain the linked room across an explicit level save and offline reopen.

**Added (task 1313)**
- Bake Scene Assets and Disconnect creates Unreal mesh, material and texture assets for the current owners. The level stays under the artist's save control.

**Checked:** Six receiver source checks and 23 room harness controls passed. Native build and cold reopen reserved for the Hub. No modeling stress workload.

<!-- README -->
append:
In Unreal, [Bake Scene Assets and Disconnect](bridges/unreal/README.md#bake-a-linked-scene-1313) writes new assets for the linked scene. Save the level to keep the actors.
