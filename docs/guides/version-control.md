# Version control for a Blendity project

Open **Window → Version Control**. The path at the top identifies the project these operations affect. Use an installed Git for local work. To work with GitHub.com, choose **GitHub → Check GitHub account**. **Sign in with GitHub CLI** provides a command you can copy into your terminal to finish browser sign-in. Check the account again when you return.

## Clone or start a project

- **File → Clone from GitHub** opens the clone form. Enter the repository's GitHub.com HTTPS URL and an absolute path to a new or empty folder outside the current project. Review the destination before confirming. After cloning, choose **Open cloned project in new editor** to work in that folder.
- To start history for the open project, choose **Repository Setup** in Version Control. Leave the URL blank for local history. To link a repository that already exists on GitHub.com, enter its HTTPS URL. **Preview repository setup** shows which local changes will be made. **Confirm operation** initializes Git if needed, adds a project `.gitignore` if the file is absent, and records the requested origin if the project has none. Setup leaves existing remotes and ignore files intact and preserves the separate push confirmation.
- The suggested `.gitignore` leaves `Blendity.project` and `Assets/` visible to Git. It excludes generated caches, local recovery files and private collaboration data. If setup retains your existing `.gitignore`, check its patterns and the file list before staging. Git actions apply to the exact project worktree. A subdirectory of an unrelated repository requires a different project location.

## Review and commit

Save your scene, then choose **Refresh status**. Each changed path has two columns. The first shows its state in the index, the second shows changes in the working tree. For example, `MM` means a file has both staged and unstaged modifications. `??` identifies an untracked file. [Git status format](https://git-scm.com/docs/git-status#_short_format)

Select a file. **Working diff** compares its working copy with the index. **Staged diff** compares the index with the last commit. Use **Stage selected** or **Unstage selected**, then confirm. Repeat for the files you want to include. Enter a message and choose **Commit staged** to review and commit the full index. When Git requests an identity, enter both author fields before retrying.

## Inspect the branch graph

Open **History** to see recent commits from local branches, fetched origin refs and the current HEAD. Colored lanes connect commits to their parents, including the multiple parents of a merge. Select a row to read its full commit ID, parent IDs, author, date and message. Use **Older commits** and **Newer commits** to move through the loaded window. **Refresh history** reads local Git again. Use **Fetch** separately to update the remote-tracking refs. The graph shows up to 64 commits and 128 refs. Git has the older history.

## Branches and sync

Choose **Git branches** in the status bar or click the branch name in **Project Git**. Search the local and origin groups. **Create from HEAD** makes a local branch. To work on it, select **Switch to** and confirm. **Track origin/** creates a local tracking branch and switches to it. The picker reads cached references. Opening it makes no network request.

Open **Branches and sync** to check the destination. **Fetch** downloads the matching branch from the GitHub origin. Fetch before **Pull fast-forward** to apply its latest changes. If the histories diverge, **Merge upstream** starts a merge after confirmation. **Push branch** asks you to confirm the branch and destination.

Choose **GitHub tools** to inspect pull requests. If you previously entered a different URL, **Use project origin** restores the linked repository. Under **Draft PR**, **Use current branch** fills in the head branch. Push your commits before reviewing the draft.

Save your scene, Board and Paper, and finish active file jobs before changing the working tree. Checkout closes saved Board and Paper documents so they can reopen from the new revision. Reopen the project outside live collaboration before performing a checkout. For a project with unsupported repository settings, the panel reports which step requires external Git. A rejected push or stale snapshot leaves feedback at the top of the panel. Refresh and review the current state before retrying.

## Resolve a scene conflict

Select an unmerged file and choose **Compare conflict**. The panel shows the common base, local version and incoming version. Missing versions are marked as absent. Each available version shows metadata and, for plain text, a short excerpt. Preview never opens the scene or runs its components. [Git's three conflict stages](https://git-scm.com/docs/git-merge#_true_merge)

Choose **Use base**, **Use local** or **Use incoming** and confirm. Choosing an absent version accepts deletion. To keep the opposite version alongside a local or incoming choice, enter a new project-relative filename in an existing directory. Review that copy separately when staging the resolved merge. After resolving every conflicted path, commit the staged merge result.

If Git may have changed the open scene on disk, choose **Reload Scene from Disk** to open it through the normal scene loader. **Keep Editor Copy for Next Save** keeps the current scene in memory and permits a later save to write it back. If a reload would discard subsequent edits, the editor prompts about those edits.

## Publish and review on GitHub

On **Publish**, check the account and enter the destination repository's HTTPS URL. Initial private publication supports one parentless commit containing regular files. Review its commit ID and file list before confirming creation. Once creation is verified, confirm attaching the new repository as origin. Then choose **Push branch** and confirm the branch and destination separately. If creation returns an uncertain result, inspect the repository on GitHub before continuing.

On **Pull requests**, refresh the list, select a pull request, and inspect its description, changed files, commits and checks. **Open pull request on GitHub** opens the review page. To propose a change, push your branch, choose **Draft PR**, enter the pushed head and base branches, title and description, then review and confirm. Submit reviews and merge on GitHub.

Use Tab to move between controls and Space or Enter to activate a focused button. Scroll or use the paging buttons for longer lists. The status bar's job tray also lets you cancel an active operation.
