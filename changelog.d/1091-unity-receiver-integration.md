## 2026-12-22 (round 1091): Unity Live Link refreshes its connection after Play

**Asked:** Keep Unity imports isolated when reconnecting or changing render pipelines.

**Changed (task 1091, ADR 0055, 0086, 0178, 0183)**
- Unity reports the active pipeline and supported extensions, checks each session and discards incomplete transfers on disconnect. Existing senders can continue using the original stream.
- The receiver looks for its root in the active scene, pauses during Play and requests a fresh sync on return.

**Checked:** Standalone C# framing and recovery checks and isolated compilation against Unity 2022.3.22f1 assemblies. Joined editor checks pending.

<!-- README -->
after: Unreal Live Link accepts static Auto Collider sets
  Unity pauses imports during Play and reconnects on return. Its Live Link window shows the active render pipeline and session.
