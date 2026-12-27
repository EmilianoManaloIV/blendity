## 2026-12-26 (round 1421): Align the 1.2.6 app and bridge versions

**Asked:** Identify the release candidate and all four bundled bridges as 1.2.6 while preserving 1.2.5 interoperability.

**Changed (task 1421, ADR 0123)**
- Added artist release notes with upgrade checks, known limitations and a migration guide.
- Aligned the application version, installer example, bridge descriptors and discovery labels. The Unreal plugin descriptor advances to numeric revision 6.
- The candidate four-peer probe checks the 1.2.6 label. The historical relay remains pinned to 1.2.5 by default, with a separate explicit 1.2.6 mode. Live Link capabilities continue to use negotiated protocol versions.

**Checked:** Offline packaging and receiver controls cover archive contents, mixed descriptor rejection and the separate 1.2.5 and 1.2.6 relay expectations. Joined builds and native verification remain with the Hub.
