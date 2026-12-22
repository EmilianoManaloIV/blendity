## 2026-12-20 (round 867): Model exchange warnings and round trips

**Asked:** Show what a model export can lose and check the results against a known shape and rig.

**Changed (task 0867)**
- Export options summarize format limits. The project guide lists the files to keep together and checks for the receiving editor.
- Reopening a Blendity Z-up OBJ restores the original orientation. Mixed flat and smooth faces keep their individual settings. OBJ materials with overlapping name suffixes retain separate identities.
- A text USD mesh with every face assigned through subsets no longer gains an empty leading material slot when there is no default binding.

**Checked:** Added local file, material and animation cases for the Hub to run. External editor verification is separate. See task 0867.

<!-- README -->
after:   On two-core systems, heavy automatic overlap checks after large edits wait briefly for the geometry to settle (round 669).
  [Choose a model export](docs/guides/projects.md#choosing-a-model-export) and check its scale, material files and animation limits.

<!-- docs/USABILITY.md -->
after: | Four colour signals for two tab states
| The destination format could silently drop a rig or require extra files. | Export options show format limits. The project guide lists companion files and checks for the destination editor (task 0867). |
