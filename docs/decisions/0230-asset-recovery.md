# 0230: Keep generated asset identity through recovery

- **Status:** accepted under the approved 1.2.6 asset plan, rounds 033, 034, 038 and 039
- **Date:** 2026-12-26
- **Requirements:** R-01, R-06, Q-03 through Q-06

## Context
ADR 0178 protects generated meshes from deletion. A file can also serve more than one scene. Names alone cannot prove ownership or disuse.

## Decision
Keep a versioned catalog per project and destination keyed by persistent asset ID. Record engine identity, content fingerprint, source revision and scene/object references independently of paths. Use deterministic migration previews. A receiver must attest to current ownership, bytes and references and perform a guarded move including metadata. Recovery lives outside imports. Only complete matching syncs can retire unused assets. Recheck before permanent expiry under the current project setting.

## Consequences
Remote deletion alone still cannot remove files. A missing catalog or unavailable native proof leaves files untouched. Each receiver needs a native transaction or must decline the operation. Recovery requires additional storage until expiry.
