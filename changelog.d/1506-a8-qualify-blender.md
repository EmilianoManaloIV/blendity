## 2026-12-28 (round 1506): Blender float previews and reference qualification

**Asked:** Verify Blender reload, shared geometry, float previews and one-way references.

**Changed (task 1506)**
- Paired Blender accepts JPEG and linear EXR copies alongside PNG. The preview keeps floating-point highlights and releases temporary images. Automatic updates preserve a manual color-space choice within the current binding.
- The reference collector exports evaluated local triangles, world transforms and filter metadata. Generated mesh users and children of mirror objects stay out of return snapshots. Archive and restore update catalog membership after native validation.

**Checked:** 114 offline checks passed, including the joined managed geometry adapter. Both native Blender 5.2.2 suites passed, including save and reopen, float EXR decode and local return filtering. The complete editor return path awaits coordinated verification.

<!-- README -->
after: MikuMikuDance characters; **Live Link** to Blender, Unity, Godot and Unreal.
  Paired Blender previews can receive JPEG and floating-point EXR texture copies (round 1506).

<!-- docs/USABILITY.md -->
after: | Live Link took four manual steps each session
| Paired Blender accepted only PNG texture previews. (round 1506) | Compatible sessions also accept JPEG and retain linear EXR highlights. |

<!-- docs/ARCHITECTURE.md -->
after: | `tests_round382`
| `Mirror.reference_rows` and `packed_texture` | `bridges/blender/blendity_livelink/sync126.py` and `texture_files.py` | Paired evaluated reference capture and image staging (round 1506) |
