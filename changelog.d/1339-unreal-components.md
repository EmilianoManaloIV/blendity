## 2026-12-25 (round 1339): Keep Unreal mesh and camera components when saving a baked scene

**Asked:** Fix missing mesh bindings and detached cameras on offline reopen.

**Fixed (task 1339)**
- The explicit scene bake now clears the preview flag on validated native roots and camera components. The room trial reports invalid components before saving.

**Checked:** Receiver and room CPU controls. Fresh Unreal build and offline reopen pending with Hub. No modeling stress workload.

<!-- docs/USABILITY.md -->
after: | Live Link took four manual steps each session
| Saving a baked Unreal scene could lose mesh references and camera attachments. | Bake Scene Assets and Disconnect includes each owned native root and camera component in the level save (task 1339). |
