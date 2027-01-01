## 2026-12-28 (round 1471): Choose an editor for each project

**Asked:** Keep a project's preferred editor and ask before switching versions.

**Added (task 1471, ADRs 0184 and 0223)**
- Resolve the saved choice against installed editors. If the original is missing, identify its platform installer with checksums and list newer stable patches in the same series.
- Keep selection separate from saving so the artist can cancel or back up first. Reject a save if another editor changed the settings or the chosen executable disappeared.
- Keep the version choice separate for legacy projects so 1.2.6 can still read lighting overrides. Exclude older editors when the project contains newer settings.
- Check for the original installer while showing compatible editors. Explain when the original cannot read newer project settings and allow retry when availability is unknown.

**Checked:** Scratch cases in test_hub_versions cover independent projects, cancel, missing installers, stale choices and unreadable settings. Joined native runs await Hub scheduling. Geometry stress does not apply.

<!-- README -->
after: [Blendity Hub](docs/guides/projects.md) lists pinned projects, recent folders, available updates and release notes.
  Each project can remember its preferred editor and ask before switching versions.

<!-- docs/USABILITY.md -->
after: | Shift+R (Draw Piece)
| A missing preferred editor could leave the artist unsure which version would open the project. (round 1471) | Offer the original installer when available and compatible installed patches. Cancel leaves the preference unchanged. |

<!-- docs/ARCHITECTURE.md -->
after: | `project_github::execute`
| `hub_versions::resolve` (`core/hub_versions.*`) | Resolve the project preference against discovered editors and release metadata before launch. Only an explicit choice can update the settings. | ADRs 0184 and 0223 |
