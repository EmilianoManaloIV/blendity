## 2026-12-26 (round 1211): Keep Blender probe placement and texture files usable

**Asked:** Explain how linked probe settings work in EEVEE and Cycles and keep materials usable when images go missing.

**Changed (task 1211, ADR 0055)**
- Record negotiated probe-group placement, enabled state and deringing settings. Preserve reflection settings and show local lighting guidance for the active renderer.
- Pack received PNGs before linking them into materials. Keep path-only images external, isolate their color settings and retain the previous material when a replacement file is unavailable.
- Retire unused receiver-created images after reconnect when their saved provenance still matches.

**Checked:** 24 Blender bridge CPU tests and 46 existing receiver CPU tests passed. The Hub passed the initial native save and reopen fixture. Native reconnect replay and joined sender checks await Hub execution.

<!-- docs/USABILITY.md -->
after: | Live Link took four manual steps each session
| A Blender probe placement or a missing texture file could leave the result unclear. (round 1211) | The sidebar shows renderer-specific probe guidance and reports unavailable replacement maps. |

<!-- docs/ARCHITECTURE.md -->
after: | `VersionControlState`
| `photometry` and `texture_files` | `bridges/blender/blendity_livelink/` | Bound probe metadata and isolated external or staged packed image handling (task 1211) |
