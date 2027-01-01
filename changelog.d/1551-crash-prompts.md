## 2026-12-28 (round 1551): Local crash reports and editor prompts

**Asked:** Help artists copy useful crash details and describe changes to the controls and objects they use.

**Added (task 1551, ADR 0243)**
- Interactive editor sessions keep bounded operation records and a separate process checks for interrupted exits. Review reports in Hub or Window > Crash Reports. Pin reports and adjust retention and operation limits.
- Use Create AI Prompt on a context menu or Ctrl+Shift+F11 while hovering. Choose the request type, review suggested context and edit the redacted preview. Screenshots require separate review and attachment. Copying never contacts an AI service.

**Checked:** See the local verification record for 1551. Platform evidence is scoped to the tested configurations.

<!-- README -->
after: [Blendity Hub](docs/guides/projects.md) lists pinned projects
Hub and Window > Crash Reports share local crash history and let you copy a report.

<!-- docs/USABILITY.md -->
append:
- Artists can report an interrupted save and identify objects or controls without searching logs. Narrow menubar menus keep the release away from the first command.

<!-- docs/ARCHITECTURE.md -->
append:
- Local diagnostics use an editor lease and helper, bounded background event writer, recovery markers and a shared viewer. Target suggestions use scene identities and revalidation.
