# 1274: Resolve artist test headers in clean builds

- **Status:** in review
- **Authorization:** Hub follow-up to the approved 1.2.6 clean build, task 1255.
- **Requirements:** Q-03, C-01, C-02
- **Decisions:** Keep existing compiler flags and test layout.
- **Implementation:** Hub
- **PR:** Pending integration

## Goal

Resolve artist test headers with the normal dependency-free include paths. The first Windows build logged C1083 on six asset tests in D:/blab/p126/firstwin/hub_build.log.

## Scope

Correct quoted source includes in tests/artist126/{assets,quality,transport} only. Preserve all assertions, fixtures, interface files and build flags.

## Acceptance criteria

Every affected translation unit compiles without adding src to the compiler search path. Each corrected path identifies an existing header.

## Tests and checks to run

Reproduce the failure on a126_assets_catalog_test.cpp. Compile each affected file separately with Clang C++17 and inspect the include paths in all artist test owners. The Hub reruns the joined Windows build.

## Risks and edge cases

An extra include path masks this problem. Keep test-local fixture paths unchanged.

## Documentation to update

changelog.d/1274-artist-test-includes.md

## Outcome

On base 360c5841e6f3fd13602535a4bfd786afa437a5da, Clang reproduced the line 3 missing header in a126_assets_catalog_test.cpp before the change. After correcting 12 paths, each of the nine affected files passed clang++ -std=c++17 -D_CRT_SECURE_NO_WARNINGS -c FILE -o NUL. A PowerShell Test-Path check of each quoted include relative to the including directory resolved all 194 in tests/artist126 C++ sources and headers. Scoped git diff --check passed. Independent review confirmed the paths at 606ec5860. Joined MSVC verification remains open.
