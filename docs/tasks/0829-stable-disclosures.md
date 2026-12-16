# 0829: Refresh stable downloads and explain data sharing

- **Status:** in review
- **Authorization:** Owner requested macOS recovery, updated disclosures and refreshed stable downloads.
- **Requirements:** Accurate privacy information and reproducible 1.1.0 packages.
- **Decisions:** ADR 0123, 0167, 0168 and 0169.
- **Implementation:** Hub integration and hosted platform verification.
- **PR:** [541](https://github.com/EmilianoManaloIV/blendity/pull/541)

## Goal
Explain how data leaves a device and package the reviewed Blockout changes for the existing stable version.

## Scope
Recover the hosted macOS check, align Learn and the books, and allow an explicit artifact build with the existing release identity.

## Likely files
Disclosure pages, Learn, book chapters, release workflow and changelog fragment.

## Acceptance criteria
1. Explain local AI, update checks, collaboration and GitHub transfers.
2. Verify hosted checks and build outputs against the published branch.
3. Verify stable downloads, matching library archives and checksums before reporting success.

## Tests and checks to run
Run the citation and changelog checks, build the manuals and check installer smoke tests on each platform.

## Risks and edge cases
Hosted macOS runner capacity can delay execution. A stable rebuild must retain the updater identity and identify its actual source revision.

## Documentation to update
Privacy, AI disclosure, Learn, both manuals, README fragment and release notes.

## Outcome
GitHub reported runner capacity failure for job 152572420996 before test execution. The Hub requested a retry. Release verification belongs in the PR and release records.

After a second capacity failure on jobs 152880842370 and 152881283231, use the [macOS 15 ARM64 runner](https://github.com/actions/runner-images/blob/main/images/macos/macos-15-arm64-Readme.md) for compilation, unit tests, stress and release packaging. Verify the native architecture and keep the existing smoke gates.
