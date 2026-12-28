# 1273: Connect guided checks for artists

- **Status:** integration
- **Authorization:** Shared Learn edits from 077, 083, 084 and 099.
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** Use existing lessons and actions.
- **Implementation:** Hub
- **PR:** Pending

## Goal

Show how to check a ceiling material and avoid losing transparency. Explain command discovery and angled fits.

## Scope

Edit src/editor/lessons.cpp using reviewed Learn requests.

## Acceptance criteria

Office Ceiling appears under Assets, Scenes and Files. Its action opens Live Link. A cancellation hint protects source files. The Modeling and collision sections identify their controls.

## Tests and checks to run

Run the strict guide suite, compile lessons and check the Learn action in the editor.

## Risks and edge cases

Keep platform-specific button labels accurate. Avoid implying unsupported rendering parity.

## Documentation to update

Learn and changelog.d/1273-guided-checks.md

## Outcome

Pending.
Ten strict guide tests and Clang syntax passed. Independent review confirmed the lesson action. Removed duplicate modeling text and made the rotated box guidance conditional.
