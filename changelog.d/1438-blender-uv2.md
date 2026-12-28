## 2026-12-27 (round 1438): Protect Blender lightmap previews and bakes

**Asked:** Keep a valid preview when a replacement contains collapsed or overlapping UV2 triangles.

**Fixed (task 1438, ADR 0055)** Blender checks each owner's lightmap triangles before staging an atlas.
Local previews and bakes check the mesh's loop triangles, including quads. Shared boundaries and
seams are allowed. A failed update keeps the previous preview and revision.

**Checked:** Standalone Python with NumPy passed 37 Blender bridge tests and eight atlas decode
and bake job tests. Native Blender and joined checks are pending.

<!-- README -->
after: Blender keeps compound collider data as metadata only
Blender checks lightmap UVs before replacing an atlas preview or starting a local bake (round 1438).

<!-- docs/USABILITY.md -->
after: | Lighting in Blendity didn't reach the engines
| A collapsed or overlapping lightmap triangle could replace a valid Blender atlas preview. | Blender reports invalid UV2 triangles before staging a replacement and keeps the previous preview. Local bakes check the same geometry (round 1438). |

<!-- docs/ARCHITECTURE.md -->
after: | `net::Server`, `LineClient` (`core/net_server.cpp`)
| `bulk.atlas`, `lightmaps.validate_charts`, `lightmaps.check_uv` (`bridges/blender/blendity_livelink`) | Atlas preflight and native loop triangle validation use a bounding box tree with a work limit and exact float32 orientation tests per owner (round 1438). | Blender lightmap previews and bakes | ADR 0055 |
