## 2026-12-26 (round 1226): GitHub activity and pull request reviews

**Asked:** Show recent GitHub account activity and pull request review status in Version Control.

**Changed (task 1226, ADR 0169)**

- Refresh recent events for the verified GitHub account and show the repository and event time.
- Show the review decision alongside the existing pull request files, commits and checks.
- Keep display-only repository names in list and activity results. Verify the expected login to finish sign-in, and clear clone completion when the account or repository changes.
- Clear obsolete results on account changes and failed refreshes. Keep local Project Git available offline and support GitHub browsing with read-only repository access.

**Checked:** Focused Windows Clang C++17 syntax check. Independent fixtures and joined editor acceptance are tracked in the task spec.

<!-- README -->
after: Browse the active account's repositories, check visibility and access, and review a clone or private repository creation from Version Control.
Refresh recent GitHub account activity and inspect pull request reviews, changes and checks in Version Control.

<!-- docs/USABILITY.md -->
after: | Finding the right GitHub repository required leaving Version Control.
| Pull request review decisions and recent account events required leaving Version Control. | Open a pull request to see its review status, or choose Activity and refresh for the signed-in account (round 1226). |

<!-- docs/ARCHITECTURE.md -->
after: | `artist126::accounts::repositories`
| `artist126::accounts::account_activity`, `artist126::accounts::pull_review` | Version Control workers read bounded activity and review decisions with verified GitHub account identity. | ADR 0169 |
