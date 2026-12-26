## 2026-12-26 (round 1214): GitHub repository onboarding

**Asked:** Help artists find and open existing repositories or create a private one from Version Control.

**Changed (task 1214, ADR 0169)**

- Add an account-specific GitHub repository list with visibility and access labels.
- Review the selected repository, account and destination folder before cloning. Review the private destination, authorization requirement and initial files before creating a repository.
- Verify the active account around each repository page request and clear stale results. Local Project Git remains available offline.

**Checked:** Focused Windows C++17 syntax. Fixture, joined editor and live endpoint evidence are tracked in the round spec.

<!-- README -->
after: Open browser sign-in, switch GitHub CLI accounts and remember a preferred login per repository.
Browse the active account's repositories, check visibility and access, and review a clone or private repository creation from Version Control.

<!-- docs/USABILITY.md -->
after: | GitHub CLI can hold several accounts.
| Finding the right GitHub repository required leaving Version Control. | The Repositories tab lists the active account's repositories and opens the reviewed clone or private publication workflow (round 1214). |

<!-- docs/ARCHITECTURE.md -->
after: | `artist126::accounts::Cli`
| `artist126::accounts::repositories` | Version Control worker for bounded repository pages with checked account identity, visibility and access. Open and Create use the existing GitHub operation review. | ADR 0169 |
