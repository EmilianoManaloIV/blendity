## 2026-12-28 (round 1504): Unreal preview and saved scene checks

**Asked:** Distinguish linked lighting from a native lighting build and protect disconnected scenes during reconnect.

**Added (task 1504)**
- The Unreal Live Link panel explains the preview and PNG limits. Inspect paired texture copies shows dimensions, color space and estimated base-level memory for up to six transient BGRA8 copies.
- Added a geometry-only reader for native static mesh actors and a checked, read-only lookup of current and retired CPU mesh descriptions. Missing rows cannot establish deletion.
- Extended the disposable receiver test with scene baking, reload and two reconnects. The qualification runner uses a new project with auto-connect off and reopens the UV fixture in another editor process.

**Checked:** Eleven Python checks passed. Native compilation, disposable maps, package reload and the joined receiver remain unverified. No geometry operator changed.

<!-- README -->
after: Unreal Live Link accepts static Auto Collider sets with per-owner channel and trigger settings (round 964).
  Unreal Live Link identifies preview lighting and reports the dimensions and estimated base-level memory of paired texture copies (round 1504).

<!-- docs/USABILITY.md -->
after: | Live Link took four manual steps each session
| Linked light previews could be mistaken for an Unreal lighting build. (round 1504) | The panel explains what baking scene assets saves and which texture settings stay local. |

<!-- docs/ARCHITECTURE.md -->
after: | `Snapshot`, `read_snapshot`, `snapshot_light`
| `BlendityReferences::Visit`, `FBlendityProjectSync::VerifiedMesh` | Unreal Live Link Private/BlendityReferenceInventory.cpp and LinkCatalogStore.cpp | Partial native geometry inventory and scoped CPU mesh recovery lookup (round 1504) |
