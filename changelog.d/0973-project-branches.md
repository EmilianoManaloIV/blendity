## 2026-12-22 (round 973): Distinguish local and cached origin branches

**Asked** Give the branch picker the current branch, tracking target and available cached branches.

**Changed** Project Git now reports local and cached origin tips from the same reviewed snapshot. An explicit switch to an available origin branch creates a local tracking branch. Existing local names stay protected. The editor can tell a missing origin from one with an unsupported URL.

**Verification** Isolated project repositories exercise tracking, unsupported origins, ambiguous names and stale and dirty checkout requests without a network connection.

<!-- README -->
after: GitHub project operations support HTTPS cloning, private repository creation and draft pull requests.
  Project Git distinguishes local branches from cached origin branches and can create a local tracking branch.
