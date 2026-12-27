# 1421: Align 1.2.6 release and bridge versions

- **Status:** in review
- **Authorization:** Hub assignment 1421 under the approved 1.2.6 plan, extended by Hub to include artist release notes.
- **Requirements:** Q-03 through Q-06
- **Decisions:** ADR 0123 for fragments. No new architecture.
- **Implementation:** project implementer
- **PR:** Hub integration pending

## Goal
Identify the candidate and each shipped bridge as 1.2.6 while retaining 1.2.5 interoperability.

## Scope
Release metadata, artist notes, discovery strings and affected current-version checks. Preserve negotiated wire protocols, prior fixtures and baseline checks. No fold, publication or installation.

## Likely files
VERSION, packaging/windows/blendity.iss, four bridges under bridges/, tools/test_package_bridges.py, affected receiver expectations and tools/artist126/hub/four.

## Acceptance criteria
1. VERSION and installer example follow 48a814e14. All four bridge descriptors and discovery strings agree with the installer candidate expectation.
2. Produced package names and contents match 1.2.6. A mixed descriptor set fails validation.
3. Prior 1.2.5 remains identifiable without granting new capabilities. Keep historical evidence pinned.
4. Match the heading, short bullets and versioned guide link in packaging/changes-1.2.0.md. Recheck changes and known limitations against the source and latest Hub trial reports.

## Tests and checks to run
Run focused Python package, installer and affected handshake tests, inspect native expectations and check changelog and whitespace. Hub owns joined builds and independent review.

## Risks and edge cases
Avoid changing protocol versions or accepting arbitrary versions. Distinguish historical capture validators from tools that contact current clients.

## Documentation to update
changelog.d/1421-release-version.md and packaging/changes-1.2.6.md

## Outcome
On base `8d4409d75`, the application and four bridges report 1.2.6. The installer example matches, and the Unreal descriptor's numeric revision is 6. The package test covers all five archive names and byte inventories and rejects a mixed descriptor set. Current receiver expectations and the candidate four-peer relay test use 1.2.6. The 1.2.5 relay default and qualification validators retain their historical pin. An explicit candidate relay mode checks 1.2.6 at connection time. Joined builds, native receivers and independent review remain with the Hub.

Independent test-engineer passed 69 CPU tests covering package inventory, upgrade and prior delivery controls, relay version separation, four1374, Blender discovery, Unreal probe controls and historical verification. The full tools/ll125/live suite passed 14 tests including the relay and verifier. All 422 fragments passed validation. Artist notes match the versioned publisher path and local guide target. See src/editor/editor.cpp (Apply to Compatible), panels.cpp (Physics Door), livelink_window.cpp (deletion and retention), and fragments 1302 and 1407. Unity recovery and Godot teardown caveats reflect Hub reports for 1420 and 1418. These checks do not establish installed behavior.
