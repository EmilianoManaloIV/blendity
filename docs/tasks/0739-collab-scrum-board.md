# 0739: Share a Scrum board inside Blendity

- **Status:** in review
- **Authorization:** owner instructed implementation of the approved hosting, permissions, succession and Scrum plan after confirming join and access preferences.
- **Requirements:** R-01, Q-05, Q-06
- **Decisions:** ADR 0168
- **Implementation:** Named implementer, test engineer and reviewer in sequence.
- **PR:** pending joined verification.

## Goal
Track project work with shared cards and offline history in Blendity.

## Scope
Backlog, To Do, In Progress and Done columns, title and description, named assignee, priority, labels, sprint, optional scene link, and sprint and assignee filters. Store card fields individually and use ordinary shared edits and merge resolution. External integrations are out of scope.

## Likely files
Own new `src/core/collab_board.*`, `src/editor/collaboration_board.*` and focused tests. Hub owns existing collaboration worker, dialog and registry files. Use `board/` record keys and deliver contracts first.

## Acceptance criteria
1. Editors add, assign and move cards. Viewers can browse. Filters and scene links work through normal UI controls.
2. Independent offline fields merge, edits of the same field reach conflict resolution, and unrelated card deletion and creation preserve identity and order.
3. Old replicas open without board migration and keep existing records.

## Tests and checks to run
Run focused collaboration tests through built Windows and Linux executables, joined editor and relevant stress checks, and Windows/Linux/macOS CI on the cumulative head. Use isolated scratch replicas and coordinate build leases through the Hub.

## Risks and edge cases
Account for disconnects, restart and queued edits, conflicting offline changes, stale capabilities and dependency-free builds. Preserve local drafts. Record physical-network checks separately from loopback proof.

## Documentation to update
Update the collaboration guide and `changelog.d/0739-collab-scrum-board.md` with required shared-doc fragment sections. Add a Learn walkthrough where user-facing controls are introduced.

## Outcome

### Board records and editor integration

- `collab::board_edit` produces ordinary edits under `board/<card UUID>/<field>`. A title creates the card. Absent optional fields are empty, and an absent column displays in Backlog. Card identity and ordering both use the immutable UUID. Descriptions allow 8,192 bytes and other fields allow 256 bytes. See `src/core/collab_board.cpp`.
- `collab::draw_board` takes a projected board, visible scenes, the revision head, an edit capability and two callbacks. The caller supplies one `BoardDraft` per project. A field draft retains the revision where its value first changed. Reload Field discards that draft and reads the current value. See `src/editor/collaboration_board.h` and `.cpp`.
- The Hub owns the surrounding submenu, worker dispatch, permission checks and test registry. The submit callback takes `{operation, card ID, field, value, base revision}`. The worker must build the edit from that base, recheck access, project identity, card existence and before values against current state, and submit through the existing shared-edit path. Deletion checks the entire card prefix. Open Linked Scene uses the existing guarded scene switch.

### Verification

The independent test engineer wrote eleven cases in `tests/test_collab_board.cpp`. The first Windows run passed 111 of 115 assertions. Field navigation replaced pending text and the menu lacked an explicit stale-field reload. The implementation now retains drafts by card and field. After the first fixes both platforms passed 115 checks. Independent review found races around consecutive card creation, recovering an unfinished field after its card is deleted, and submitting an unchanged value. Four additional widget cases now cover those findings, pending reverts and rejected-submit retries. The revised focused MSVC and WSL GCC executables each passed all 159 checks. Both used the production popup body, Store, Project and PeerProject with isolated replicas. The Windows runner traps calls to an unused scene color-rendering path to keep the link focused. The Linux runner links the used production sections directly. Joined worker, panel registration, permission enforcement, full-platform suites and any physical-network checks remain with the Hub.

The independent code reviewer approved the scoped board module after re-reviewing the corrected code, its guide and both final run logs. The three initial review findings are resolved. The focused case registration is `tests_collab_board()` within the joined collaboration group.

The joined Windows and Linux collaboration runs also exercised a host creating a card and a connected guest moving it to In Progress, with the same revision and field values on both workers.
