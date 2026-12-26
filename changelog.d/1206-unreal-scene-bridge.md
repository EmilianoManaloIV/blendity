## 2026-12-26 (round 1206): Unreal linked scene mesh and cleanup

**Asked:** Keep linked Unreal geometry, material sections, UVs and collision in step with Blendity and preserve locally placed children.

**Changed (task 1206, ADRs 0055, 0210, 0211 and 0212)**
- Use source material slots to name native sections and import the optional second GLB UV channel.
- Preserve the last accepted mesh for malformed replacements. Keep manually added simple collision across deformation previews and rebuilds.
- Detach a local child in world space when its linked parent is removed. Retire stale preview geometry, volume groups and atlas associations while retaining shared bulk handles until an explicit release.
- Keep saved volume copies under the explicit Bake Volumes operation. Require trusted scope before applying revisioned frames.

**Checked:** Focused Windows MSVC C++17 protocol fixture passed. Unreal automation, joined Windows and Linux suites and the receiver matrix await Hub reservations.

<!-- README -->
after: Unreal Live Link accepts static Auto Collider sets with per-owner channel and trigger settings (round 964).
Unreal Live Link keeps mesh material sections and both transmitted UV channels and preserves local children when linked actors are removed (round 1206).

<!-- docs/USABILITY.md -->
after: | Getting a scene into Blender or Unity meant exporting and importing again after every change.
| An Unreal linked mesh could lose its second UV channel or leave stale previews after replacement or deletion. | Linked geometry keeps its transmitted UV channels and material sections. A malformed replacement keeps the previous mesh, and deleting a linked parent preserves local children. Use Bake Volumes to apply explicit retirement to saved groups (round 1206). |

<!-- docs/ARCHITECTURE.md -->
after: | `bridges/unreal/.../BlendityLinkProtocol.cpp`
| Unreal `read_glb`, `FillDescription`, `Rebuild` and `Remove` | Decode complete GLB updates, bind native section names and UV channels, and retire owner-specific previews and volume state (round 1206). |
