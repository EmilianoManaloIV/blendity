# 1675 Independent Unity renderer and probe ownership
- **Status:** in review
- **Authorization:** Owner requested fixes across subsystems. Independent review of 1673 found that the existing HiddenHelper marker blocks reflection ownership for hidden renderers.
## Acceptance
Use an explicit hasRenderer flag when renderMesh is false for an authored renderer. Unity keeps the renderer off but still accepts an independently enabled probe on the same owner. True helpers including legacy rows stay hidden and ineligible. Restore only previously link-hidden renderers. Keep state through delayed mesh creation and reload. No automatic project package edits.
## Ownership
| Role | Files |
| --- | --- |
| Hub | src/editor/livelink.cpp after 1673, bridges/unity/com.blendity.livelink/{Editor/LiveLinkApplier.cs,Runtime/BlendityLink.cs}, this task, changelog.d/1675-probes.md, builds |
| Test engineer | tests/test_link_history_session.cpp, bridges/unity/com.blendity.livelink/Tests/Editor/ReplayTests.cs |
| Reviewer | Read only |
Run targeted Unity EditMode tests in scratch and paired sender tests.
ADR 0253 records the separation. Review approved. Full and Lite each passed 136 checks. Linux passed 1,341 with harness. Unity 2022.3.22f1 passed all five EditMode cases, repeated with the mixed light tests. See local-build/verification/audit1650/unity1675.xml and linux1675-combined.log.
