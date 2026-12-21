## 2026-12-20 (round 912): Offset Face on tapered solids

**Asked:** Move a flat face or patch while keeping its neighbours on their planes.

**Added (task 0912)**
- Offset Face slides cap corners along the intersections of planar walls. Select the whole cap, including any splits, and enter a signed distance along its normal. Topology and attributes stay in place.
- Use a free patch or a full ring of convex walls with one wall per cap edge. Ambiguous corners, possible contact and moves that would fold a face are refused.

**Checked:** Focused modeling tests and existing Push/Pull cases passed on full and reduced Windows and reduced Linux. Joined stress verification remains open.

<!-- README -->
after: stairs, arches and columns; SketchUp-style drawing and Push/Pull.
Offset Face moves a flat cap along its normal while keeping tapered walls on their planes.

<!-- docs/ARCHITECTURE.md -->
after: | Push/Pull, bevel, bridge, push-through, ring repair, dissolve edges |
| Offset Face, signed plane offset and wall intersections | `scene/face_offset.cpp` | modeling, `pushpull` |
