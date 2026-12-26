# 1318 Blender native asset recovery

- **Status:** in review. Approved by Hub through wiring.json for 033–040.
- **Requirements:** R-01, R-06, Q-03 through Q-06. ADRs 0178, 0212, 0230.
- **Scope:** paired Blender add-on under bridges/blender, isolated tests/artist126/catalogblender, matching fragment.

## Acceptance
1. Inventory native generated IDs by purpose with durable provenance and stable destination identity. Use Blender data-block groups and logical folders inside the blend. Preserve legacy connections, source tombstones, shared and edited work.
2. Bind v1 ready and requests to completed matching inventory and session. Keep Restore/Unlink and automatic replay. Require explicit local removal confirmation and separate Blendity confirmation for two-way requests. No removal from absence.
3. Retain superseded generated meshes reversibly using native persistence. Only recover after complete sync and positive replacement evidence. Restore locally and require fresh local authorization, scope, revision, unchanged content and no references for retention expiry (project default seven days). Fail closed for unsupported assets.
4. Exercise synthetic reopen, interruption, duplicates, edited and shared assets, stale and partial frames, cancellation and retention with isolated Python tests. Hub owns native reopen, editor and live qualification. No installation or project access.
