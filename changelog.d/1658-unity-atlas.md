## 2026-12-31 (round 1658): Unity lightmap ownership checks

**Asked** Investigate the first atlas import stall in the DomeBaked scratch scene.

**Changed (task 1658)** Unity Live Link checks direct dependencies from non-target assets in one batch before writing UV2. It checks each target separately so references between targets still protect shared meshes. An atlas with no mesh writes skips the project scan. Successful imports taking at least 100 ms report phase timings in the Unity log.

**Checked** Compared the two editor files with the 1.2.7 originals. The hub owns native verification and timings. The independent test worker owns the ownership cases. Geometry stress is outside this Unity bridge change.

<!-- README -->
after: Unity Live Link applies completed Blendity lightmaps
Unity Live Link batches project ownership checks before writing lightmap UVs (round 1658).

<!-- docs/USABILITY.md -->
after: | Live Link took four manual steps
| The first atlas import held Unity's editor during the DomeBaked scratch run. | Unity Live Link batches ownership checks and reports phase timings for slow atlas imports (round 1658). |

<!-- docs/ARCHITECTURE.md -->
after: | `Link::Impl::lightmaps`
| `ImportAtlas` and `AtlasDependencies` in Unity's Live Link editor | Each atlas checks only its prospective UV2 writes against a fresh union of non-target dependencies and individual target references. | Unity asset ownership | task 1658 |
