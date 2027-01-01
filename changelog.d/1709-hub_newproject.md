## 2026-12-31 (round 1709): Disable libraries through a preferences folder alias

**Fixed** The Hub now resolves the preferences folder consistently when listing installed editors and disabling downloaded libraries. An alias such as macOS /var could previously prevent the Hub from moving the archive aside.

**Checked** The installation test verifies the resolved library path, cancellation, retention of the original archive contents and preservation of the launcher. The Hub reproduced the original failures through a Linux path alias. The combined Hub tests passed 1,226 checks on Windows Full and 1,228 each under direct and aliased Linux test roots.

<!-- docs/USABILITY.md -->
after: | Menus and tooltips said Unity's keys
| A preferences folder alias could prevent the Hub from disabling downloaded libraries. | Installations resolves the same folder for discovery and confirmation, preserving the archive and launcher (task 1709). |
