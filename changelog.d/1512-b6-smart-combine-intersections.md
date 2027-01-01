## 2026-12-28 (round 1512): Smart Combine shared walls

**Asked:** Choose how each pair of rooms connects while keeping the rooms editable.

**Changed (task 1512, ADRs 0129 and 0206)**
- Preview shared walls on upright, unscaled, world-aligned box rooms. Keep both walls by default. Flag ambiguous contacts for manual review.
- Apply individual choices with ordinary editable cuts and a two-sided partition. Recheck the preview and opening sizes before grouping.

- Check up to 2048 active pieces on a background worker and refuse previews over 256 contacts. Scripts use `blockout wait` after `blockout join --smart`. Distant rotated rooms no longer produce warning rows.

**Checked:** Added scene fixtures for Keep, a two-material partition, Remove, doorway and arch cuts, stale previews and refusal. Native tests and stress await the joined Hub build.

<!-- README -->
after: Bend individual Blockout pieces along a path with the Curve modifier.
  Preview shared box-room walls and choose which to keep, consolidate, open or connect with a doorway or arch.

<!-- docs/USABILITY.md -->
after: | Building a room or a blockout from several shapes meant
| Joining rooms could lose an intentional partition. (round 1512) | Smart Combine starts each shared wall on Keep and previews ambiguous contacts before editing. |

<!-- docs/ARCHITECTURE.md -->
after: | `blockout_snapshot`, `blockout_snapshot_hash`, `blockout_piece_objects`
| `blockout_preview_intersections`, `blockout_smart_combine` (`scene/blockout_intersections.cpp`) | Validate per-wall choices before grouping with B4 and adding editable cuts and partition pieces. |
