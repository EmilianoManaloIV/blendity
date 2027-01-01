## 2026-12-28 (round 1495): Preserve linear lightmap pages during export

**Asked:** Keep bright texels, chart borders, directional lighting and all four shadow channels intact.

**Added (task 1495, ADRs 0213 and 0226)**
- Encode a validated atlas as linear BAP1 or separate full-precision EXR planes. ZIP uses the negotiated image encoder. Uncompressed EXR is available for local files.
- Refuse incomplete planes and size limits that would require filtering across chart borders. Keep the existing texture transfer rules.

- Send Scene Atlas checks saved lightmap preferences before replacing a bake. The BAP1 receiver requires linear HDR and cannot accept EXR files.

**Checked:** Static integration and fragment checks. Full and Lite decode tests await the joined build.

<!-- docs/ARCHITECTURE.md -->
after: | `Link::Impl::lightmaps`, Unity `LiveLinkApplier`
| `image_export::export_lightmap` | `image/lightmap_export.cpp` converts a validated bottom-first atlas to BAP1 or top-first FLOAT EXR planes. The caller retains the light assignments. | ADR 0213 | task 1495 |
