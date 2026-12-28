# 1307: Track the Unreal room environment across reconnect

- **Status:** in review
- **Authorization:** Hub follow-up to round 1285, plan 097
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** ADR 0055 and 0086. Scratch observer only.
- **Implementation:** roomunreal with independent testing and review
- **PR:** Hub integration pending

## Goal and scope

Trial C failed the strict world inventory despite two linked gradient updates in Lobby.log lines 1934 and 1949. Change only tools/artist126/hub/room_unreal and the round documents. Leave product sources and native records untouched.

## Acceptance criteria

1. Obtain the sole valid transient sky actor from the current applier's environment_0 group inside the staged lighting translation unit. Require the same editor world and exact actor membership.
2. Require the first actor retired at reconnect, a fresh replacement and its survival through stair deletion. Preserve rejection of every unaccounted actor irrespective of name.
3. Require new native evidence. No retroactive acceptance of trial C.

## Tests and risks

Run offline staging and rejection controls, original capture rejection, fragment and whitespace checks. Watch missing or ambiguous groups, stale helpers, reused identity and changed staging anchors. Hub retains all native builds and engine trials.

## Evidence

Independent testing passed all 15 controls with `py -B -m unittest discover -s tools/artist126/hub/room_unreal`. Trial C capture hashes matched the receipt. Its original records still fail the extra actor gate and lack environment identity. The staged whitespace check and `py -B tools/dev/changelog.py check` passed. See [the trial instructions](../../tools/artist126/hub/room_unreal/README.md#environment-ownership) for the required fresh Hub run. Native compilation and acceptance remain open.

Independent review approved the staged observer and strict inventory checks.
