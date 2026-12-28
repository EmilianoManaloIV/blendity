## 2026-12-27 (round 1450): Verify Unity atlas identity on fresh import

**Asked:** Resolve a first-import replay failure on Unity 2022.3.22f1.

**Fixed (task 1450)**
- The atlas replay test checks the native texture, persistent asset identifiers and pixels across the renderer boundary. Unity can return distinct managed wrappers for the same asset.
- The test preserves link reference checks and tracks both accepted pages through stale updates and Undo. Runtime behavior is unchanged.

**Checked:** Unity 2022.3.22f1 Built-in EditMode atlas replay on disposable fresh and reused projects.
