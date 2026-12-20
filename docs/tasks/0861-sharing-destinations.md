# 0861: Sharing destinations and permissions

- **Status:** in review
- **Authorization:** owner-approved usability pass, Hub assignment on bf1ec7ae
- **Requirements:** R-01, R-07, Q-05, Q-06
- **Decisions:** ADRs 0055, 0168, 0169, 0181 and 0191
- **Implementation:** project implementer
- **PR:** [#548](https://github.com/EmilianoManaloIV/blendity/pull/548)

## Goal
See which project, peer or repository an operation affects, and what can be changed, before committing to it.

## Scope
- Live Link, Network and Collaboration, Version Control and the GitHub handoff. Use current session and repository snapshots.
- No credentials in help, no permission expansion, protocol or file format changes, live remote publication or automatic connection.

## Likely files
- src/editor/livelink_window.cpp, collaboration_panel.cpp, version_control.cpp and version_control_github.cpp
- tests/test_livelink.cpp, test_collab_host_menu.cpp and test_version_control.cpp

## Acceptance criteria
1. Identify local project, live destination and permission scope. Never present a stale session as permission to write.
2. Name the current Git branch or pending destination and the files involved. Keep preview and publication distinct.
3. Help, hover and cancellation make no remote write. Verify disconnect, denied write and reconnect behavior.
4. Preserve stale callback rejection, dirty checkout checks and existing explicit confirmation.

## Tests and checks to run
- Hub runs 0861 fixtures and related editor, Live Link, collaboration and version control tests on Windows and Linux, full suite in CI per ADR 0134.
- Hub runs editor stress and disposable loopback and repository checks. Keep real accounts, projects and remotes out of these checks.

## Risks and edge cases
Late session updates, replaced projects, inactive transport builds, role restrictions, long filenames, secret-bearing links and narrow panes.

## Documentation to update
- changelog.d/0861-sharing-destinations.md per ADR 0123.

## Outcome
Prepared for Hub validation. No external writes or runtime results claimed.

## Source and verification notes
- src/editor/livelink_window.cpp draw_livelink_window reads the live Link client snapshot after Start or Stop. Discovery is unchanged. src/editor/livelink.cpp Link::client_names supplies the peer labels. Live Link is one-way on loopback per ADR 0055. The independent inbox remains separate.
- src/editor/collaboration_panel.cpp sharing_access reads the NetworkView from src/editor/collaboration_worker.cpp. Filtered users may have specific transform grants. Worker::submit still rejects general edits on a filtered copy. The disconnected copy cannot use old grants. No links, passcodes or offer payloads are used to generate access hints.
- src/editor/version_control.cpp draw_version_control_git builds a paginated staged list only when requesting review. It uses the inspected porcelain index column, not unstaged or untracked changes. Conflicts remain in the conflict workflow. src/core/project_git.cpp execute verifies the snapshot on write. A push uses the reviewed branch tip and origin. A checkout can replace tracked files, and no speculative file diff is advertised. src/editor/version_control_github.cpp separates preview, private creation, attachment and push.
- Run the 0861: filters in livelink and editor. tests/test_livelink.cpp uses two fresh loopback clients across a listener restart. tests/test_version_control.cpp exercises real pointer input with disposable command doubles. Also run the private creation, changed-scene, dirty pull and old-project cases, and tests/test_project_git.cpp for real disposable repositories including stale staging and dirty branch switches.
- Run collaboration with RTC and without it. tests/test_collab_host_menu.cpp Network window (0834) uses fresh local editor roots and checks permissions, filtered note refusal, link secrecy and disconnect. tests/test_collab_worker.cpp passcode guests uses a fresh filtered store, a denied note, a grant downgrade on reconnect, a stale base and rejected capture. Allow loopback only. Check the network access line, disabled hints, branch, project and origin in both themes and narrow docks. Never use a live account for publication fixtures.
