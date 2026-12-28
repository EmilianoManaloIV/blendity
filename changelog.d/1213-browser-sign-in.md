## 2026-12-26 (round 1213): GitHub browser sign-in

**Asked:** Open GitHub sign-in in the browser, then verify and switch stored accounts from Version Control.

**Changed (task 1213, ADR 0169)**

- Open GitHub's device page from the GitHub panel. The fixed GitHub CLI login command runs in the user's terminal, where GitHub CLI shows its one-time code.
- Verify the active account after refreshing or switching. Store the preferred login by GitHub repository in local editor preferences.
- Provide sign-in expiry and cancellation guidance. Local Project Git stays available throughout.

**Checked:** MSVC C++17 syntax check of the account module and Version Control GitHub panel. Joined editor acceptance is pending.

<!-- README -->
after: GitHub project operations support HTTPS cloning, private repository creation and draft pull requests.
Open browser sign-in, switch GitHub CLI accounts and remember a preferred login per repository.

<!-- docs/USABILITY.md -->
after: | Reviewing a scene conflict required leaving the editor.
| GitHub CLI can hold several accounts. | Version Control verifies the active GitHub account, opens the device sign-in page, and remembers a preferred login for each repository (round 1213). |

<!-- docs/ARCHITECTURE.md -->
after: | `project_github::execute`
| `artist126::accounts::Cli` | Version Control worker for GitHub CLI account lists and verified switching. Browser authorization stays in the user terminal and preferences store only a login identifier. | ADR 0169 |
