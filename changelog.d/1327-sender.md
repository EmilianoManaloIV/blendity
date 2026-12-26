## 2026-12-26 (round 1327): Check paired inventory owner limits

**Asked:** Resolve the paired sender regression after catalog integration.

**Changed (task 1327)**
- Exercise all five policy inputs with the largest supported scene owner. Check exact decimal revisions through UINT64_MAX, catalog version, retention and rejection of complete inventories containing an unsafe owner. Production behavior is unchanged.

**Checked:** Focused Windows sender and reconcile groups. No stress run because only tests changed. Joined builds remain with the Hub.
