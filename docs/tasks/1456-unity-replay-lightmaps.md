# 1456 Isolate Unity replay lightmaps between tests

- **Authorization:** Hub 1456 following the confirmed 1.2.5 Built-in order failure
- **Status:** in review
- **Scope:** ReplayTests.cs fixture fields, setup and teardown, plus changelog
- **Decisions:** Reuse the existing 1.2.6 fixture without changing production lighting or assertions.

## Reproduction and acceptance

On ce6f52f37, the atlas Undo test left two color pages installed after the additive test scene closed. The next chart test inherited those pages and its UV2 check failed. Save the original lightmaps and mode after startup validation and before opening the additive scene. After reactivating the original scene and closing the test scene, restore mode then maps if captured, and reset the snapshot.

## Verification

Compare the three fixture additions with 1.2.6 and the passing isolated Built-in 2022.3.22f1 fixture after removing only scratch traces. Check the recorded bulk, atlas Undo, chart and directional control results, including unchanged directional texture identities. Run whitespace and changelog checks. No new editor run.
