## 2026-12-28 (round 1516): Sign in to GitHub through the browser

**Asked:** Connect a GitHub account without typing terminal commands or saving credentials in project files.

**Changed (task 1516, ADR 0169)**
- The GitHub worker opens GitHub's device page and asks GitHub CLI to copy a one-time code. It checks the active login after authorization. Cancelled and unsuccessful attempts return no account.
- GitHub CLI manages credentials. The worker ignores token overrides and the CLI configuration directory override during browser login and verification.

**Checked:** Added isolated command and browser fixtures for account changes, cancellation, missing tools, offline and revoked access. Native execution and shared editor controls remain with the Hub.

<!-- README -->
after: GitHub project operations support HTTPS cloning, private repository creation and draft pull requests.
Browser sign-in uses GitHub CLI to copy a one-time code for the GitHub device page (round 1516).

<!-- docs/USABILITY.md -->
after: | Getting Blendity meant building it or unpacking CI artifacts.
| GitHub sign-in required a terminal command. | Open the GitHub device page and paste the one-time code copied by GitHub CLI (round 1516). |

<!-- docs/ARCHITECTURE.md -->
after: | `project_github::execute`
| `project_github::Op::BrowserLogin` | Opens the fixed device page, delegates sign-in to GitHub CLI and verifies the active login on the worker | ADR 0169 |
