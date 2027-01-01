# 1698 Quoted Sequencer names
- **Status:** in review
- **Authorization:** Owner requested audit and fixes across the editor.
- **Requirements:** Q-05
- **Decisions:** reuse split_quoted
- **Implementation:** Hub, one-line fix
- **PR:** withheld

## Goal
The initial 1697 speed edit failed because only add recognized quoted names. Support artist names with spaces throughout Sequencer commands.

## Scope
|Owner|Files|
|---|---|
|Hub|src/editor/editor_commands.cpp, tests/test_animation.cpp, this spec and changelog.d/1698-quoted.md|

After 1696 in the same test file. No new verbs.

## Acceptance criteria
1. Rename an instance to a multi-word name, adjust its speed and remove it using quotes.
2. Existing unquoted inputs and adding a quoted asset still work.

## Tests
1698, Sequencer regressions, command and documentation audits.

## Documentation to update
Round fragment.

## Outcome
The 1698 test in tests/test_animation.cpp passed all five assertions on Full, Lite and WSL Linux.


Independent review98 approved. Final combined verification in local-build/verification/audit1650/*98.log passed all eight filters on Full (2254 checks), Lite (2253) and WSL Linux. Focused results only.
