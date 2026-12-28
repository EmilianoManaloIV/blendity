# 1455 Keep Unity lightmap identity checks compatible with Unity 6

- **Authorization:** Fix remaining 1.2.5 and 1.2.6 test failures
- **Scope:** BulkTests.AssertAtlasPage and changelog only
- **Status:** in review

## Reproduction and acceptance

Unity 6000.6.7f1 rejects GetInstanceID with CS0619 when compiling the first-import atlas test. Follow the existing Live Link Unity 6000.5 API guard. Compare entity IDs on recent Unity versions and instance IDs on earlier editors. Preserve all native equality, persistent identity, pixel and Undo checks. Verify the Unity 2022 branch is unchanged after preprocessing and check the Unity 6 test with the current URP package.
