## 2026-12-25 (round 1221): Review branch actions

**Asked:** Preview project assets before creating, switching or merging a branch.

**Changed (task 1221, ADR 0169)**
- Preview exact Git trees before confirmation and recheck the repository and target before writing.
- Support local fast-forward merges on unprotected branches and explain how to proceed when Git review is required.

**Checked:** The disposable Git room verified previews, stale state, cancellation, creation, switch, protected main, a fast-forward and refused divergence. Divergent merges require external Git. Joined editor verification is pending.

<!-- README -->
after: The branch picker shows upstream status
  Preview affected files before confirming branch creation, a checkout, or a local fast-forward merge.
