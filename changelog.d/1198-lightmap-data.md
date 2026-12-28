## 2026-12-25 (round 1198): Validate and retain HDR lightmap channels

**Asked:** Keep bright lightmap pixels, directions and four shadow mask channels.

**Changed (task 1198, ADRs 0183 and 0114)**
- Validate the current renderer binding and decode the negotiated atlas into separate linear lighting planes.

**Checked:** The focused atlas cases cover a bright patch round trip, unsupported channels, truncation and preserving the previous page. Joined editor and receiver verification remains with the hub.

<!-- docs/ARCHITECTURE.md -->
after: | `lightmap_layout`, `LightmapUvCache`
| read_bound_page() (editor/artist126/lighting/a126_lighting_data.cpp) | Validate the current renderer binding and decode the negotiated atlas into separate linear lighting planes. | Task 1198 |
