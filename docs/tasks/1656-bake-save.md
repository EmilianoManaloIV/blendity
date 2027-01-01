# 1656 Baked Save As
- **Status:** in review
- **Authorization:** Audit failure at tests/test_lighting.cpp 12115.
## Investigate
Read-only diagnosis first. The saved file must be B with its matching lighting folder. Verify by mouse before replaying commands. Do not weaken the requirement on destination. Inspect tests/test_lighting.cpp and save logic. Report scope for the repair.
Mouse verification passed Save As from GalleryDome to DomeBaked with Lightmap-0.hdr, LightmapDir-0.hdr and ReflectionProbes.bin retained. Hub now owns tests/test_lighting.cpp. Assert independently expected paths and nonempty data after polling pending jobs.

Windows Full and Lite focused acceptance passed (175 checks each across 1653-1657, local-build/verification/audit1650). Independent review cleared findings. Linux and desktop follow-up tracked in 1650.
