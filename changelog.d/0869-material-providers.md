## 2026-12-20 (round 869): Choose a source for materials and images

**Asked:** Find additional free materials and check the source of standalone images.

**Changed (task 0869, ADR 0195)**
- Window > Materials > Online now offers Poly Haven PBR textures and separate Openverse image discovery alongside ambientCG. A Commons image requires matching source and CC0 evidence. Uncertain results stay links.

**Checked:** Provider metadata inspected. The offline Source Page fixture checks the tooltip and selected destination without launching a browser. Offline fixture execution is tracked in task 0869.

<!-- README -->
after: Recreated materials can be assigned at the original path immediately after they are saved (round 671).
  [Choose a material provider](docs/guides/online-materials.md) for credited Poly Haven materials or source-checked Wikimedia PNGs through Openverse.

<!-- docs/USABILITY.md -->
after: | The render image panned with the middle button only
| Material searches only offered one provider. | Choose Poly Haven, ambientCG or separate Openverse images and check the source before import (task 0869). |
