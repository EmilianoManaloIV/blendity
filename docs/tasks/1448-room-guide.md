# 1448: Explain the 1.2.6 room pilots and migration limits

- **Status:** in review
- **Authorization:** Hub assigned 1448 under the approved 1.2.6 plan following release review 1258.
- **Requirements:** R-06, Q-03 through Q-06
- **Decisions:** ADR 0123 for changelog routing. No architecture change.
- **Implementation:** project implementer
- **PR:** Hub integration pending

## Goal
Give artists usable upgrade instructions and distinguish observed room behavior from unverified support.

## Scope
Only the 1.2.6 guide, its focused tests, this spec and fragment. Leave all 1.2.5 files and release packaging untouched.

## Likely files
docs/guides/artist126/README.md and tests/artist126/guides/test_candidate_guide.py

## Acceptance criteria
1. Replace proposed release claims and internal signoff tasks with artist instructions, concrete per-destination fallbacks and honest limits. Keep existing migration, rollback, Learn, UV and collision guidance accurate. Explain Unity scene-wide lighting override and recovery risks.
2. Distinguish independently reviewed 3559 scope and old handshakes from 901f observation verifier results and e9ae independent first-room review per the newer close1252.md. Identify specialized senders and e9ae reuse of 901f objects. No final release, installed GUI, matched rendering or recovery credit.
3. Test real links, preserved actions and limits, the three distinct evidence scopes and negative copies that overstate results.

## Tests and checks to run
Run focused Python guide tests in strict joined Learn mode, changelog validation and whitespace check. No builds or native launches.

## Risks and edge cases
Later supervisor results supersede initial scheduling text. Keep a pilot observation separate from general support for a renderer or package.

## Documentation to update
changelog.d/1448-room-guide.md and the 1.2.6 guide.

## Outcome
On 59c5443e6 the independent test engineer passed 14 focused guide tests including nine negative copies. All 24 tests passed with BLENDITY_REQUIRE_GUIDE_LESSON=1 and `py -B -m unittest discover -s tests/artist126/guides`. Changelog validation accepted 458 fragments. Independent review pending. Evidence in C:/blab/p126/returns/auditfour3559.md, four901f.md, foure9ae.md and the superseding close1252.md.

Compared run/observations.json and run/timeline.jsonl under D:/blab/f35, f901 and fe9. Each lists four verified destinations and 12 connections. The earlier bridge identified as 1.2.5, the later two as 1.2.6. The e9ae result concerns one fixture with a dedicated sender. Changed Unity and Blender bridges still need separate verification. See also returns/close1257.md. The Unity warning follows bridges/unity/com.blendity.livelink/Editor/LiveLinkWindow.cs:23-32 and LiveLinkRecovery.cs:325-405. No installed editor or rendered acceptance inferred.
