## 2026-12-21 (round 918): Measure the first visible paint dab

**Asked** Distinguish feedback during a stroke from the committed surface.

**Changed** The stress survey samples the rendered sphere under the brush on the press frame. It runs an immediate stroke and another after the surface is ready. Each uses its own editor and surface.

**Checked** A neutral brush with changing coverage did not count as a visible red dab. A missing scene sample or missed press is reported separately from release.
