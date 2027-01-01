# 1525: Connect project creation and installations

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task U3 for local implementation
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Connect project creation and installations as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for U3 is the behavior below. Dependencies include U1, H3, H4, H5, H6, H8 and U7.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/editor/hub_newproject.cpp, src/editor/hub_newproject.h and tests/test_hub_newproject.cpp. U1 owns the factory declaration and the Hub owns shared registration.

## Acceptance criteria
1. Show templates, target, rendering settings, versions and optional libraries. Confirm no editor starts while browsing.
2. Preserve existing project data and unaffected behavior. Only queue a new project after H3 creation succeeds. Keep template defaults editable until confirmation.
3. Show H4 installation and library presence without probing. Use H5 for project choices, H6 for backup before upgrades, and preserve direct scene hints on dispatch. Cancel without writing.

4. Hub Q5 repair authorization covers local Windows installers through H6, official version-specific checksums, Full or Lite choice, verified optional library archives and restore to a new folder. Missing-version prompts must retain direct scene requests after installation. No native runs in this slot.

5. Approved review repair 6. Show effective lighting and performance with their Global or template source, keep per-project source selection independent and recheck defaults before creation. Compare displayed values to persisted settings and retain prior regression cases.

6. Windows run 2 repair. Distinguish the Mobile template from the mobile target and preserve independent selections through project creation. Retain all previous shell and installation checks.

## Tests and checks to run
Drive U1 Shell frames with mouse events and inspect pending startup requests, H3 settings and failure behavior in scratch. Run affected groups and relevant stress sections under hub coordination.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1525-u3-connect-project-creation-and-installations.md

## Outcome
Implemented locally on 5e67f8624 in src/editor/hub_newproject.cpp. creation_page routes both U1 sections. create_project applies U7 defaults after H3 success. Installations::refresh uses H4 and H8 validation with an empty candidate list and null launcher. confirm_version gates dispatch on H5 persistence after the H6 backup offer.

tests/test_hub_newproject.cpp defines test_hub_newproject for joined registration. py tools/dev/changelog.py check passed for 471 fragments. Hub build slot, joined execution and independent review pending. Q5 follow-up adds install_local_editor, native_install, manage_libraries and H6 restore_backup through perform. Official release checksums come from the matching tag per packaging/publish_release.sh write_checksums. Windows legacy AppIds cannot coexist with an existing per-user legacy registration. The shell and adapter tests include staged package tampering, library disabling and restore. Native code remains unexecuted under the Hub resource schedule. Browsing shows H4 presence without probing library loadability.

Review finding 6. In src/editor/hub_newproject.cpp, rendering_source shows the Global or template value per field. create_project rechecks the preview before H3 creates any files and applies only the chosen overrides. tests/test_hub_newproject.cpp covers Mobile with Global defaults, changes while browsing, and a per-project lighting choice without changing the Global store. Static patch checks only, joined execution pending the Hub slot.

Windows run 2. groups24.log lines 36–44 show three failing cases. The target button overwrote the template rectangle under Mobile in ui::Context::button. The target now reads Mobile target. tests/test_hub_newproject.cpp checks the Mobile template with its Android default and Game with the mobile target. All previous checks remain. Static verification only for this repair, pending the Hub rerun.
