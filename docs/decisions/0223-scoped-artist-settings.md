# 0223: Scoped artist settings

- **Status:** accepted under the owner-approved 1.2.6 plan 006 (task 1161)
- **Date:** 2026-12-25
- **Requirements:** R-01, Q-03, Q-04, Q-05
- **Relates to:** ADR 0027 and task 1161

## Context
A lighting override may equal the project default today and still need to survive a later default change. Repository account choices must stay local.

## Decision
Store explicit choices by scope, stable identity and key. Resolve defaults on read, including project lighting for objects. Use separate Store instances for project and local preferences. Persist a deterministic, versioned single line per store. Missing data means defaults. Reject incompatible or damaged records as a unit and let the caller retain the original. Use value copies for edit cancellation and undo snapshots. Keep Blendity.settings beside the project manifest and Blendity.local.settings beside the user preferences. Use the project file publisher for atomic replacement after comparing the previously loaded bytes.

## Consequences
Only explicit overrides take space. Callers supply stable identities and bind the right instance to each persistence boundary. New keys need schema validation and older readers must preserve unreadable payloads. Store opaque local account IDs only. Hold a nonblocking operating system lock across comparison and replacement. A competing editor must reload before retrying. Writers that bypass this protocol remain outside its protection.
