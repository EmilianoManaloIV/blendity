## 2026-12-28 (round 1485): Filter automatic engine references

**Asked:** Let artists narrow automatic imports and keep their choices across project sessions.

**Changed (task 1485, ADR 0223)**
- Build the selection controls from fields advertised by the connected destination. Match exact layer and collection membership, prefab and visibility together. Keep unsupported choices in project settings for later use.
- Return a separate filtered result so the inventory can hide a placement without removing its identity.

- Open reference review from Live Link and save recovery policy, days and supported filters together. Reject stale saves and checkpoint visibility changes against delayed updates.

**Checked:** Static checks against R1 and C3. Focused scratch tests await the joined build.

<!-- README -->
after: MikuMikuDance characters; **Live Link** to Blender, Unity, Godot and Unreal.
Automatic engine references can be filtered by layer, collection, prefab and visibility where supported (round 1485).

<!-- docs/USABILITY.md -->
after: | A .blend or an Unreal level
| Switching destinations could expose unavailable reference filters. (round 1485) | Show supported fields and retain other choices for the next connection. |

<!-- docs/ARCHITECTURE.md -->
after: | `Snapshot`, `read_snapshot`
| `reference_filters::Filters` (`scene/reference_filters.*`) | Match identified engine placements against project choices and adapter capabilities | Project settings (ADR 0223) | task 1485 |
