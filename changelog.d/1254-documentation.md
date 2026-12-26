## 2026-12-25 (round 1254): Rehearse Live Link upgrades on copies

**Asked:** Verify the 1.2.6 Learn guidance, destination compatibility, migration, release notes and diagnostics against the release candidate.

**Changed (task 1254, ADR 0123)**
- Added an Office Ceiling rehearsal with per-destination native and rendered checks, a conversion cancellation case and offline rollback.
- Drafted compact Learn guidance and candidate notes. Compatibility stays unverified pending feature-freeze evidence.

**Checked:** Baseline control labels and diagnostic commands inspected in the editor source. Joined builds and receiver checks are pending feature freeze. This round changes documentation and adds no geometry or timing workload.

<!-- README -->
after: Unity Live Link applies completed Blendity lightmaps from
[Rehearse a 1.2.6 Live Link upgrade on copies](docs/guides/artist126/README.md) and check Office Ceiling, cancellation and rollback (round 1254).

<!-- docs/USABILITY.md -->
after: | Whether Live Link would stall heavy work with several engines connected was unknown,
| Upgrading a linked project calls for a way to check destination data before using the candidate. | The [1.2.6 candidate guide](guides/artist126/README.md) shows how to check Office Ceiling on copies, cancel a lossy conversion and restore the saved project offline (round 1254). |
