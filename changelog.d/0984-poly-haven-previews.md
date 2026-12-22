## 2026-12-22 (round 0984): Show Poly Haven material previews

**Asked:** Fix missing or distorted previews when browsing online materials.

**Changed (task 0984, ADR 0195)**
- Poly Haven search shows named textures, includes categories and loads previews from the provider's image CDN. Preview tiles preserve image proportions and transparency against a neutral background. Repeat visits can reuse decoded previews in memory. A missing preview leaves the source available.

**Checked:** Compared the official texture catalog and a 255 by 256 PNG thumbnail with provider metadata. Added offline regressions. Joined native runs pending.
