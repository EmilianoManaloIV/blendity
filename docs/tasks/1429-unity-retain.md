# 1429: Keep a verified Unity original when recovery cleanup is blocked

- **Status:** in review
- **Authorization:** Hub 1429 on 540f5bb0e, pairunity8 restart
- **Requirements:** 1.2.6 safe recovery and protection of unknown references
- **Decisions:** none needed
- **Implementation:** reload1429
- **PR:** pending Hub integration

## Goal
Allow explicit recovery of an interrupted package with the original still present, even when safe deletion cannot be established.

## Scope
Both D:/blab/rooms126/pairunity8-{normal,comparison}/reload.log:348 reject owner 75 at a dirty persistent object. An empty path and a registry name cannot establish absence of references. Keep every deletion, expiry and initial packing guard. No reference exemptions, automatic pins, launches or fixture changes.

## Likely files
- bridges/unity/com.blendity.livelink/Editor/LiveLinkRecovery.cs
- tools/artist126/hub/paired/unity/{PairProbe.cs,paired.py,README.md}
- tests/artist126/pairunity, changelog.d/1429-unity-retain.md

## Acceptance criteria
1. A negative production usage check defers cleanup. Neither dirty unknowns nor user references authorize deletion. Exceptions and failed deletes cannot become successful deferred outcomes.
2. Explicit keep rechecks current retirement, imported GUID, clean asset and metadata digests, package and journal. Pin in place without restoring files or granting expiry. Reject changed evidence.
3. Preserve first pack and strict committed restore verification. Verify retained recovery separately with distinct evidence, existing edited/shared controls, room, deletion and reverse/cancel gates.

## Tests and checks to run
Compiled C# method controls, paired Unity Python suite, RecoveryCheck, reference compilation against 2022 and 6000 with and without probe, fragment and whitespace checks. No native stress applies.

## Risks and edge cases
Never use a second scan as permission. A stale UI row, edited or missing asset, corrupt bundle, catalog change or non-drained connection must fail closed.

## Documentation to update
Local paired README and round fragment.

## Outcome
19 paired controls, 23 storage controls and four Unity reference compilations passed. Native trials reserved to Hub.
