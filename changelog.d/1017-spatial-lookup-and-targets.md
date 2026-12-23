## 2026-12-22 (round 1017): Spatial lookup for Volume Groups

**Asked:** Sample independent cameras and listeners without adding physics components and test actor shapes in changed regions.

**Added (task 1017)**
- Index analytic boxes and convex members in world space, retire unloaded or invalid replacements, and filter targets by kind and layer. Actors support point or sphere queries. Native trigger contacts remain separate.

**Checked:** Focused scenarios cover transforms, lobby boundaries, target filters and invalid inputs. Joined platform and stress results belong to the pass verification.

<!-- docs/ARCHITECTURE.md -->
after: | `blockout::build`,
| `vg124::SpatialIndex` (`scene/vg124/query.h`) | Changed members occupy cells at a power-of-two scale chosen by their world bounds. Point and sphere queries return sorted IDs and interior depths in metres. Convex members use the Blockout hull builder. | Task 1017 |
