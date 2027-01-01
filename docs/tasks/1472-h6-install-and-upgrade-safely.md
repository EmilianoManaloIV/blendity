# 1472: Install and upgrade safely

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task H6 for local implementation
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Install and upgrade safely as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for H6 is the behavior below. Dependencies include H4, C4.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/core/hub_install.h and .cpp, tests/test_hub_install.cpp, tests/test_hub_install_packaging.py and versioned packaging paths under packaging/windows and packaging/macos. Linux already versions its archive and AppImage. Hub owns shared registration, UI and launch wiring.

## Acceptance criteria
1. Verify package hashes, offer a backup, interrupt an upgrade and restore the prior copy. Test Windows, macOS and Linux packaging without publishing.
2. Preserve existing project data and unaffected behavior. Require a backup decision before an upgrade. Copy a closed project to a new sibling, verify the copy and allow restoration to another new sibling without replacing newer work.
3. Use ADR 0033 release checksums and the H4 directory registry. A cancelled or interrupted native installation must leave the prior version selectable. Use the C4 journal for sequencing successful registrations. Never run a real installer in verification.
4. Keep the versioned macOS drag target and support the existing mounted license and launcher paths in release.yml without editing the workflow (review finding 1).

## Tests and checks to run
Exercise the acceptance case and a failure path in scratch. Run affected groups and relevant stress sections under hub coordination.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1472-h6-install-and-upgrade-safely.md

## Outcome
Local candidate on 5e67f8624. hub_install::install uses releases::installer, releases::sum_for, net::sha256_file, C4 RevisionJournal and H4 register_editor. prepare_upgrade and restore_backup verify closed project trees and reject incomplete receipts. Windows and macOS packages get versioned destinations. Linux already versions its local artifacts.

The mounted-path regression failed on the missing relative link before repair. Four package layout tests passed with py -3 -B tests/test_hub_install_packaging.py -v. Git Bash -n passed for packaging/macos/make_dmg.sh and packaging/linux/make_packages.sh. py -3 -B tools/dev/changelog.py check passed for 471 fragments. git diff --check passed.

Pending Hub integration of C4, H4, registration of test_hub_install, UI prompts, native adapter and coordinated Windows and Linux tests. tests/test_hub_install.cpp covers cancellation, damaged copies, interrupted migration and installation, hash failure, replay and stale revisions. No native build, package execution or installation in this worktree.
