## 2026-12-28 (round 1526): Clone a GitHub project from the Hub

**Asked** Choose a branch and check project status before opening the editor. Keep other projects intact when retrying a failed clone.

**Added** Check the active GitHub account or sign in through the browser. Review the repository and folder before cloning. A failed transfer leaves partial files alone. Choose another empty destination to retry. On a clean new clone, select a local or cached origin branch before opening. Existing checkouts can show local changes and cached tracking counts.

**Fixed** Opening the same project from another Hub page waits for cloning or switching to finish. Retry to use the updated editor preference.

**Checked** Clang C++17 syntax checks passed against the producer headers. Scratch retry, branch selection and Hub interaction tests await the joined editor run.

<!-- README -->
after: GitHub project operations support HTTPS cloning, private repository creation and draft pull requests.
  The Hub can sign in through the browser, clone a project, switch branches on a fresh clone and show cached sync status.

<!-- docs/USABILITY.md -->
after: | Getting Blendity meant building it or unpacking CI artifacts.
| A failed GitHub clone left artists unsure which folder was safe to retry. (round 1526) | The Hub keeps partial files, rejects occupied destinations and lets artists review a new folder. |
