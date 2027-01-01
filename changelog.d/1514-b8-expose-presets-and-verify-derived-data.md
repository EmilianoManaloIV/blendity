## 2026-12-28 (round 1514): Editable domes and observatories

**Asked:** Start from a dome or observatory, adjust its dimensions and keep the room editable.

**Changed (task 1514, ADR 0129)**
- GameObject > Blockout > Architecture offers Domed Ceiling and Observatory. The first leaves the rim open. The second starts with a floor and a 15-degree aperture.
- Add a solid or hollow hemisphere or a spherical room. Set Sphere Height, Cut Angle, Inverted, Open Rim and Pole Opening in the Inspector. The selection wire follows the retained section.
- Use `blockout add dome 4 3 90` for a dome with a 4 m radius and 3 m height. Use `blockout add observatory` for a room with a view of the sky.
- Learn explains Free, Blockout and Editor snapping and walks through opening an observatory roof and removing its floor.

**Checked:** The initial implementation passed Clang C++17 syntax checks with B2, B4 and B7 headers. The updated sphere and lesson regressions await the joined native run and Blockout stress.

<!-- README -->
after:   stairs, arches, columns and cut spheres with open or closed rims; SketchUp-style drawing and Push/Pull.
  Start with a domed ceiling or observatory and edit the radius, height, rim and aperture in the Inspector.

<!-- docs/USABILITY.md -->
after: | Laying out rooms meant a box and a slightly smaller hollow
| The Add menu could not make spherical rooms directly. (round 1514) | Choose Room (Sphere) or Room (Hemisphere) under Blockout, or start with Domed Ceiling or Observatory under Architecture. |
