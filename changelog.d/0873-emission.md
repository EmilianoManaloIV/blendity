## 2026-12-20 (round 873): Textured emission

**Asked:** Make textured emitters predictable on neutral surfaces and detect changed lighting inputs.

**Changed (task 0873)**
- Pick mesh lights using the mean linear color multiplied by each emission channel. A bright outer pixel in an odd-sized image can now contribute even when the smallest mip level is black.
- Unlit Checker and Noise materials can cast light even when only their second color is bright.
- Preview and saved lighting keys include the emitting texture, color space and mapping settings.

**Checked:** Added a dark-room panel fixture with separate CPU paths, a conditional GPU gather and interactive preview checks. See task 0873 for execution status.

<!-- README -->
after:   On two-core systems, heavy automatic overlap checks after large edits wait briefly for the geometry to settle (round 669).
  [Check a glowing panel](docs/guides/lighting.md#checking-a-glowing-panel) against a neutral floor in Preview Lighting.

<!-- docs/USABILITY.md -->
after: | Four colour signals for two tab states
| An emission map change could leave old lighting marked current. | The lighting key includes the map and how the material samples it (task 0873). |
