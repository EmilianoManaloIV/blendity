## 2026-12-22 (round 1043): Unity Volume Group runtime

**Asked:** Keep a visit active while an actor crosses adjoining triggers and let a project choose its responses.

**Added:** Unity players aggregate contacts per Rigidbody. Local bindings connect gameplay events, listener audio and optional camera-driven rendering Volume weights. Removing an override restores the other groups and the original level.

**Checked:** Added Play Mode tests for lobby crossings, compound actors, refresh, cancellation, shared audio and optional rendering weights. Engine execution awaits coordinated verification.

<!-- README -->
after: Unity Live Link receives static Auto Collider parts with triggers, physics materials and layer masks.
Unity Volume Groups support local UnityEvents, AudioSource levels and optional rendering Volume weights (round 1043).

<!-- docs/ARCHITECTURE.md -->
after: | `bridges/unreal/.../BlendityLinkProtocol.cpp`
| `BlendityVolumeGroup`, `BlendityVolumeRelay`, `VolumeChannels`, `VolumeDepth` | Unity player contact aggregation and local scalar overrides | Unity trigger callbacks and optional rendering Volume | task 1043 |
