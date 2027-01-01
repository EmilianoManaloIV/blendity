## 2026-12-28 (round 1461): Saved project settings

**Asked:** Keep older projects usable and preserve unfamiliar settings when saving.

**Added (task 1461, ADR 0223)**
- Project defaults for templates, rendering, mesh history, imports, engine references and image export. Missing settings require no write. Legacy edits can retain newer and unknown records.
- Guard saves against stale reads using the existing project file publisher.

**Checked:** Added project_settings cases for missing files, legacy and future records, competing writers and malformed input. Native execution awaits the Hub build slot.

<!-- docs/ARCHITECTURE.md -->
after: | `core/jobs.*`
| `core/project_settings.*` | Project defaults, explicit overrides and a legacy view of Blendity.settings (round 1461) | Project preferences | Project Settings |
