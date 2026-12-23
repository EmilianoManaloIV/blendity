## 2026-12-22 (round 1033): Keep Volume Groups through Bake and Join

**Asked:** Keep selected regions together when baking, restoring or joining objects.

**Changed**
- Bake moves analytic boxes and hulls from active piece branches onto the baked object. Unbake uses retained piece IDs to return them. Mesh and live Blockout joins preserve their world placement and group membership.
- Trigger references keep their original collider identity. Check the Console for members needing repair when an owner disappears or a transform cannot be recovered.

**Checked:** Added focused remapping tests for transformed owners and missing sources. Joined editor execution is tracked by the Hub.

<!-- README -->
after: Bend individual Blockout pieces along a path with the Curve modifier.
  Keep Volume Group boxes and hulls in place through Bake, Unbake and Join.
