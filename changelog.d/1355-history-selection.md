## 2026-12-26 (round 1355): Keep History labels readable with missing metadata

**Asked:** Restore selection coverage for the Base scene commit in the Version Control History refresh regression.

**Fixed (task 1355)**

- History rows and tooltips add a separator only when the author or date is present. Clicking a row still selects its full commit ID.

**Checked:** The focused History suite reproduced six label and tooltip failures before the fix and passed all 86 checks afterward. Joined editor checks remain pending. Geometry stress does not apply to label formatting.

<!-- README -->
after: GitHub project operations support HTTPS cloning, private repository creation and draft pull requests.
  Version Control History shows commit subjects and any available author and date details (round 1355).

<!-- docs/USABILITY.md -->
after: | Reviewing a scene conflict required leaving the editor.
| Missing author or date details left empty fields in History row labels and tooltips. | History adds each commit detail when available (round 1355). |
