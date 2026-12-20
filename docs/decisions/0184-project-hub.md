# 0184: Local project bookmarks

- **Status:** accepted
- **Date:** 2026-12-19
- **Requirements:** R-01, R-07

## Context
Separate editors share preferences and can close in any order. Projects can live on disconnected volumes.

## Decision
Store a separate bookmark per absolute project path under the preferences directory. Keep pins independent of project startup writes. Refresh only the timestamp on a verified record and publish new or damaged records by atomic replacement. Automated startup and window checks skip the Hub and bookmark writes. Read bookmarks when opening the Hub and check the destination on demand. Launch using the existing project command line. Use the updater release list and Version History for notes.

## Consequences
Saving preferences in another editor cannot replace the project list. Forgetting a path leaves its files intact. After moving a project, open the new folder and forget the previous location.
