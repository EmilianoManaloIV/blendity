# Artist workflow acceptance

Run both journeys with the Hub on the joined candidate. Recruit one person
new to contributing a project change in Blendity and one experienced artist.
Assign distinct anonymous codes such as P01 and P02. Record hands-on attempts,
where each participant gets stuck and any help they need. Record the joined
revision and the build identity in the session evidence. Use synthetic project
data and capture only the test window and disposable repository.

## Preparation

1. Generate and verify a pristine 002 patterned room with the joined
   `tools/artist126/room/a126_room_fixture.py` using `prepare NEW_DIRECTORY`
   followed by `verify DIRECTORY`. Keep the verified source copy read-only.
   Separately run the 089 reference controls with
   `py -B tools/artist126/quality/a126_quality_reference.py selftest`,
   then use its `generate NEW_DIRECTORY` and `check DIRECTORY/reference.json`
   commands on a separate scratch directory. Record both fixture identities.
   The small 089 controls and the 002 room have different geometry.
2. Give each participant a separate copy in a nested project directory inside
   a disposable Git repository. Set `BLENDITY_PROJECT` to that nested path.
   Set `BLENDITY_PREFS_DIR`, `BLENDITY_CACHE_DIR` and `BLENDITY_TRASH` to
   separate scratch directories. Start from a known clean checkout with a
   local synthetic Git author and a branch for each run. Keep the source
   fixtures, personal projects, preferences and remotes outside this setup.
3. Commit a two-line text file at the repository root and add an ignore rule
   for a scratch cache path. Before the commit task, change its first line
   and stage it, then change its second line and leave that change unstaged.
   Add an untracked asset and create an ignored cache file. Capture this
   starting state and the expected staged blobs.
4. Prepare two branches from a common commit where each side changes the
   same tracked PNG to a different valid image. Use generated images from
   the patterned-room fixture. Record the exact two blob hashes and choose
   an unused sibling filename for the incoming version. Introduce the binary
   merge conflict after the commit task and before the recovery task.
5. Start the new contributor in Simple mode using the pointer and the
   experienced artist in Advanced mode using the keyboard. Use a long
   branch or asset name and a narrow panel at high DPI in at least one
   session. Keep a clean scratch preference profile with the stock
   Modeling layout for comparison.

## Walkthrough

| Worksheet task | Participant actions and expected result |
| --- | --- |
| `model` | Open the room and switch to the Modeling workspace. Find Push/Pull in the context toolbar or command search, select an editable wall face and extend it by 0.25 scene units. Compare its final extent with the marked starting extent. Undo once to recover the original extent, then Redo once to reapply the edit. Check that the patterned ceiling and the floor retain their materials, face assignments and orientation. Save the scene. |
| `commit` | Open Version Control. Review the Changes view and the partially staged file. Stage the saved scene while keeping the existing partial selection. Check the commit preview, then commit with a synthetic message. Compare the commit's blob IDs with the staged values and check that the unstaged hunk and untracked asset remain in the scratch tree and the ignored cache stayed out of the commit. |
| `recover_conflict` | In Version Control select the conflicted PNG in Conflicts, choose Compare conflict and inspect base, local and incoming. Set the unused opposite-version path, choose Use local and cancel at confirmation. Check the file, conflict stages and unused path are unchanged. Repeat and confirm. Refresh status so the path is no longer unmerged, then open and compare both PNGs against the recorded local and incoming blobs. |
| `reset_workspace` | In the Modeling workspace pin a tool, hide or reorder another control and rearrange a panel. Close and reopen the isolated editor to verify customization persists. Use the workspace restore-defaults action and compare visible controls, order and panels against the clean profile. Save and reopen the edited room and confirm its geometry and materials still match the saved state. |

Capture actual action, visible status and expected versus observed state.
Include the target Git paths and before/after status, staged or resolved blob
IDs, and the pertinent screenshots or recording offsets. A Boolean check is
true only after it is observed. A missing control, inaccessible action or
failed state test stays in the worksheet.

## Dependency evidence

- `072_connected_git` links the joined Connected workflow report. Verify its
  Git matrix covers two accounts, nested projects, partial staging, untracked
  assets, ignored caches, binary conflicts and offline work. Review exact
  commits, branch restoration, paused sync, rejected push without force,
  confirmation before remote actions, draft pull request and review. Use the
  Hub's isolated hosted workflow evidence for the account and PR checks.
- `088_accessibility` links the joined UI matrix report. Verify keyboard
  and pointer coverage in both modes across all five themes, narrow widths
  and high DPI. Check long names, visible and escapable focus, text status
  independent of color, preserved shortcuts, search, favorites and reset.
- `089_patterned_room` links the joined fixture report with 002 source
  manifest and hashes, and the 089 deterministic mesh, texture and probe
  references. Verify the exact input copies used for both journeys and the
  unchanged pristine fixture.

Report missing or failed dependencies to the Hub. The two hands-on runs and
the linked matrix reports are required for round 098.

## Worksheet

Run from the checkout root with Python 3. Use UTF-8 for redirection and keep
the worksheet and evidence together in a scratch directory. On Windows use
`py` if `python` resolves to the Store alias. In Windows PowerShell, pipe the template
output to `Set-Content -Encoding UTF8 SHEET.json` to avoid UTF-16 redirection.

    python -B tools/artist126/journey/journey.py template > SHEET.json
    python -B tools/artist126/journey/journey.py check SHEET.json --revision FULL_JOINED_GIT_SHA
    python -B -m unittest discover -s tests/artist126/journey

Use the full lowercase joined Git SHA for the worksheet, dependency reports
and final attempts. Each dependency and attempt points to a distinct,
nonempty local evidence file via a path relative to the worksheet and its
full lowercase SHA-256. A short per-task report can point to recordings and
logs with offsets. Include observed state and outcomes in the report and
the worksheet. Keep captures, fix records and evidence outside the checkout.

Outcomes are `pass`, `fail`, `cancelled` and `blocked`. A successfully
observed cancellation within conflict recovery is a check on a passing
attempt. Use `cancelled` when a participant stops before finishing the task.

Keep previous attempts in order. After a failed, cancelled or blocked
attempt, append a fresh attempt on a restored scratch copy. Use its
`change` object to summarize the fix or remedy and link a separate local
evidence file with `path` and `sha256`. Include the earlier build SHA in
its original entry. Multiple retests can reference the same remedy. The
latest attempt for every task must pass on the joined revision.

The checker verifies the worksheet structure, revisions and file hashes. An
independent reviewer must inspect the referenced results, participant
observations and fixes before recording acceptance. Synthetic unit-test
records exercise the checker.
