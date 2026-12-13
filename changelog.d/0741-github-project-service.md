## 2026-12-13 (round 741): GitHub project service

**Asked:** Clone projects, publish reviewed files privately, and inspect or draft pull requests from Blendity.

**Added (task 0741, ADR 0169)**

- Use the active GitHub CLI account for GitHub.com HTTPS operations. Browser sign-in runs in the user's terminal.
- Clone into a new or empty project directory. Review the regular files in a single parentless commit, confirm the repository, then create the private destination for a separate push.
- Show pull request descriptions, commits, changed files and check states. Draft creation verifies a pushed branch and recovers the matching open request after an uncertain response.

**Checked:** Ten focused cases passed all 113 checks on Windows and Linux. The installed Windows tools cloned a public repository and loaded live PR details. Private creation and draft submission were exercised with fixtures.

<!-- README -->
after: MikuMikuDance characters; **Live Link** to Blender, Unity, Godot and Unreal.
  GitHub project operations support HTTPS cloning, private repository creation and draft pull requests.

<!-- docs/USABILITY.md -->
after: | Getting a scene into Blender or Unity meant exporting
| Publishing a project made it hard to tell which committed files would be shared. | Review the commit and its tracked paths before creating a private repository. An initial commit must have only regular files and no parents. Pushing it takes a separate confirmation (round 741). |

<!-- docs/ARCHITECTURE.md -->
after: | `net::Server`, `LineClient`
| `project_github::execute` (`core/project_github.*`) | Worker service for GitHub CLI account, HTTPS clone, committed-file review, private creation and pull requests | ADR 0169 |
