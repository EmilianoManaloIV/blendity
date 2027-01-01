## 2026-12-28 (round 1490): Explicit VRChat components in Unity

**Asked:** Keep ordinary Live Link sync from changing VRChat setup.

**Changed (task 1490, ADR 0100)**
- Unity ignores inferred avatar and spring data and leaves the scene root alone. Explicit native components still sync, with Pipeline Manager selected separately.
- Explicit updates reuse only components the bridge recorded on that object. Manual descriptors and pipeline managers stay untouched, and a manual PhysBone can coexist with a linked one.
- The replay checks ordinary sync before selecting components and reconnecting. A third scratch project exercises the bridge without SDK types.

**Checked:** The seven offline replay gate tests passed. Unity replay and SDK checks await a Hub slot.

<!-- README -->
after: Unity Live Link receives static Auto Collider parts with triggers, physics materials and layer masks.
  Unity Live Link adds VRChat components only when selected (round 1490).

<!-- docs/USABILITY.md -->
after: | An avatar's VRChat setup (view, lip sync, eye look, PhysBones)
| Ordinary sync added VRChat components to worlds and rigs. | Add the desired components in Unity or Blendity. Choose Pipeline Manager separately (round 1490). |

<!-- docs/ARCHITECTURE.md -->
after: | `avatar_message`, `springs_message`, `AvatarSent`
| `LiveLinkApplier.Dispatch`, `OnVrcComponents` (`LiveLinkVRChat.cs`) | Only explicit `vrccomponents` frames apply SDK setup. Inferred rig and spring metadata no longer changes Unity components. | ADR 0100 | task 1490 |
