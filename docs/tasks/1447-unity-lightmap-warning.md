# 1447: Warn before overriding Unity lightmaps

- **Status:** in review
- **Authorization:** Hub closeout 1258 on a97309549, 1.2.5 documentation only
- **Requirements:** Q-03 focused documentation checks
- **Decisions:** ADR 0123 changelog fragment
- **Implementation:** guide1447
- **PR:** Hub integration

## Goal
Help Unity users protect the saved scene before allowing automatic lightmap replacement.

## Scope
Add the warning to the notes and link it from the Unity guide. Preserve the material caveat and other guidance. No receiver or 1.2.6 edits.

## Likely files
- packaging/changes-1.2.5.md
- docs/guides/live-link-125.md

## Acceptance criteria
1. Before the enable instruction, explain backup, incoming bakes on reconnect, possible whole-scene detachment including unlinked objects and the limit of switching off.
2. Give the same warning in the Unity section and link the notes. Match bridges/unity/README.md lines 50–58 and LiveLinkWindow.cs lines 23–32.

## Tests and checks to run
Check warning placement and links, guide validation, fragment and whitespace. Independent testing then review. No builds or launches.

## Risks and edge cases
Distinguish detaching lighting from deleting files. Switching off prevents future overrides without undoing the import.

## Documentation to update
changelog.d/1447-unity-lightmap-warning.md

## Outcome
Both warnings match the Unity window and README. Independent testing confirmed placement, the link and unchanged material caveat. Guide validation passed 11 profiles and rejected three invalid copies. Review evidence goes to the Hub return.
