# 1367: Frozen Unity Mansion receiver

- **Status:** Approved for dispatch by owner-approved 1.2.5 Hub receiver1367 assignment, #555 at 214db0f36.
- **Requirements:** Q-03, R-05, ADRs 0211, 0213, 0216. Diagnostic only.

## Goal and scope
Bind Unity captures to one live applied session in trusted disposable scratch. Follow 1365 v1. No public protocol changes, ordinary capture changes, display implementation (1369), source implementation or qualification credit.

## Acceptance criteria
1. Explicit opt-in only. Process 0 then 66 at 60 Hz, mono, new capture and revision, increasing actual application boundary, same live session and camera. Reject malformed, stale or reordered controls and replay.
2. Check settled sync, applied Unity meshes, materials, direct light, retained page on 11 and stale page removal on 10 at 66, actual camera and static time support before readiness. Observe evaluated clock and shader global separately from engine frame counters.
3. Guard application and fingerprint real content and controls from ready through completion. Abort on drift, unexpected traffic, disconnect, timeout, sender abort or capture failure. Release on both success and failure. No ACK before both saves and matching completion.
4. Use 1369 frozen output, validate observed metadata and hash original files. Atomic single-use receipts in caller-provided local scratch only.

## Files and checks
Unity Editor receiver partial, LiveLinkClient and stream readiness, standalone transaction logic and .meta files, focused CPU regressions in tests/ll125 and changelog.d/1367-unity-freeze.md. Independent test then review. Hub owns joined compilation, live URP control and Mansion repeats, abort/reconnect, visual and release checks.

## Risks
Application counts must identify the actual session boundary. Unsupported clocks, renderer controls and unobserved edits cannot earn parity. Source and receiver must discard any aborted run.

## Implementation and evidence
- LiveLinkApplier.BeginMansionCapture accepts a trusted, fresh absolute run directory containing 0 and 66 from the batch pilot, once per bound applier. Call AdvanceMansionCapture each editor update until true. After ACK 66 wait for the sender to exit before disconnecting. AbortMansionCapture cancels. The 120-second watchdog runs between synchronous operations.
- MansionTransaction validates 1365 phases and hashes the four original images before ACK. LiveLinkClient.MansionDrained and Messages cover the live boundary including hello. Apply aborts the diagnostic before handling unexpected traffic. Disconnect and assembly reload release resources.
- MansionCapture observes a manual static PlayableGraph and reads its dedicated shader global during the URP camera callback. Unity frame and Time counters remain separate. No animated content or built-in shader time synchronization is supported. The bridge requires the 1369 CalibrateFrozen and CaptureFrozen methods and fails closed without them.
- Static fixture checks use read-only 1132 v20cd next/pin0 and pin66 unity.bin. Mesh 10 west extent in Unity goes from -0.25 to -0.5. Lamp 999991 is mixed with no baked direct lights. Camera 12 only changes name. Review required these checks and same camera instance and evaluated matrices across shots.
- Independent tests added tests/ll125/MansionTransactionTests.cs and test_1367.py. Windows py -3 -B tests/ll125/test_1367.py passed. The 1365 Python validate_run at 3545613a1 accepted the synthetic C# pair. Independent review approved after fixes. Also reject directories occupying abort marker paths.
- CPU Roslyn compilation of the bridge sources against Unity 2022.3.22f1 and 6000.6.7f1 reference assemblies passed. No joined display, live socket, editor, GPU or parity evidence. Hub must run joined pilot, repeats, failure/recovery, visual audit, CI and release gates.
