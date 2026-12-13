## 2026-12-03 (round 663): Preserve the publication index timestamp

**Asked:** Ensure the publisher captures reviewed edits made within Git's index timestamp interval.

**Changed (task 0663)**

- Preserve the timestamp of the locked index when copying it to the publisher's private index. Cover equal-length, same-timestamp edits and the existing post-lock checkout with local bare remotes.

**Checked:** The original publisher reproduced the stale blob on Windows Git Bash and Ubuntu WSL. The corrected publisher passed twice per platform with fresh ordinary and fixed-timestamp fixtures. Bash syntax and branch cleanup checks passed on both platforms.
