# 1286: Check source-relative includes on the joined test tree

- **Status:** integration
- **Authorization:** Follow-up to 100 and 1274.
- **Requirements:** Q-03 through Q-06
- **Implementation:** Hub
- **PR:** Pending verification

## Goal

Catch newly integrated native tests relying on a local compiler search path.

## Scope

Use source-relative includes for recoverywire tests. Verify quoted includes in artist test directories with a regression test.

## Acceptance criteria

Build without an extra source include directory. Report an unresolved path before compilation.

## Tests and checks to run

Compile the recovery native test with default includes. Check all joined native test files and a deliberate bad path.

## Risks and edge cases

Do not require a full compiler invocation for the path check. Leave unrelated external headers untouched.

## Documentation to update

changelog.d/1286-joined-includes.md

## Outcome

Win2 build uncovered the recovery test issue after initial source fixes.
