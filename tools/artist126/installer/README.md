# Blendity 1.2.6 Windows installer rehearsal

## Check the extracted full payloads

Use Python 3.11 or later and separately extracted, disposable 1.2.5 and 1.2.6 full installation trees. Use the installations assembled by Inno Setup from the retained 1.2.5 installer and the round 100 candidate. Keep both trees fixed while the check runs. The candidate build must use the frozen revision and package digest from round 100. The check requires all four bridge descriptors to report 1.2.5 in the prior tree and 1.2.6 in the candidate. Use package provenance to establish the executable versions.

```powershell
py -3 -B tools/artist126/installer/rehearse.py $priorTree $candidateTree
if ($LASTEXITCODE) { throw 'Installer payload rehearsal failed' }
py -3 -B -m unittest discover -s tests/artist126/installer
if ($LASTEXITCODE) { throw 'Installer rehearsal tests failed' }
```

The first command checks the launcher, full executable, runtime anchors, licenses, icon, manual and four bridge entry points against the layout in [Inno Setup](../../../packaging/windows/blendity.iss) and the [Windows release job](../../../.github/workflows/release.yml). In a private temporary directory, it overlays the candidate onto a copy of the prior install and checks the candidate bytes. In a second copy it stops during the launcher copy and checks the partial write. Both cases restore the prior files and directories from verified backups and compare their inventories and SHA-256 hashes. Restoration removes files and directories added by the candidate. In each case the command checks a separate synthetic project's bytes before and after rollback. A successful JSON report includes both cases and both unchanged input inventories. Linked, incomplete, identical or overlapping inputs and failed comparisons are errors.

Compare each extracted tree with the complete payload expected from its matching source checkout, clean distribution and generated icon. Set the variables below to those build inputs and retain both JSON comparison reports with the installer hashes. Investigate any missing, extra or changed file reported by the comparator.

```powershell
py -3 -B tools/vg124/install/rehearse.py $priorDist $priorTree --source-root $priorSource --icons-root $priorIcons --type full
if ($LASTEXITCODE) { throw 'Prior full inventory mismatch' }
py -3 -B tools/vg124/install/rehearse.py $candidateDist $candidateTree --source-root $candidateSource --icons-root $candidateIcons --type full
if ($LASTEXITCODE) { throw 'Candidate full inventory mismatch' }
```

## Verify the installers in a disposable Windows VM

Keep a disposable Windows account, a clean VM snapshot and a separate directory outside the VM for evidence. Stage the retained 1.2.5 installer, the candidate installer, and the Office Ceiling project and migration steps from the [artist guide](../../../docs/guides/artist126/README.md). Record the VM build, frozen source revision, both installer SHA-256 hashes, full and lite selections, and exact guide revision. Match the candidate SHA-256 to round 100 before using it. Use only synthetic project copies and settings. Capture each attempt in an Inno Setup log with `/LOG="C:\Rehearsal\attempt.log"`.

1. On a clean snapshot, install the candidate in the full configuration. Select the desktop shortcut and scene association. Inspect the Start menu and desktop targets and confirm both resolve to the installed `Blendity.exe`. Open from each shortcut and confirm the full executable runs from that directory. Follow the editor's bundled manual and locate all four local Live Link installer sources. Confirm their paths correspond to the expected bundled payload. Open a copied scene with the file association. Repeat from a clean snapshot with the lite configuration. Confirm the launcher works offline without the full executable or bundled runtime, and open the same scene copy.
2. Restore the clean snapshot and install the full 1.2.5 installer. Create representative preferences and save the prior Office Ceiling project. Preserve an original outside the working project directory, capture its file inventory and hashes, and make a separate working copy. Record the prior install, shortcut targets, association, registration and settings. Take a baseline VM snapshot with the editor closed.
3. Upgrade the 1.2.5 install in place using the full candidate. Recheck both shortcuts, the full process path, the manual, bridge sources and file association. Start once with `Blendity.exe --no-libs` and record the fallback process path. Confirm that recorded settings carry forward and work on both paths. Disconnect the VM network and reopen the working Office Ceiling copy. Check the scene and its resources against the guide. Cancel the unsafe conversion, close the editor, reopen the copy and verify it is usable. Hash the preserved original and compare it with the pre-upgrade inventory.
4. After the completed upgrade, export the attempt log and observations. Restore the prior VM snapshot and repeat the prior shortcut, launch, settings, bundled links and offline scene reopen checks. Compare the prior install and preserved original project with the baseline. Record the recovery method and any difference.
5. Start again from the baseline snapshot. Interrupt the candidate once after files have started copying and before setup completes. Record the interruption method, the stage and the observed on-disk change. If setup rolls back on cancellation, record that result and compare with the baseline. Preserve logs before restoring the VM. Restore the baseline if needed and repeat the same prior shortcut, launch, bundled links, settings, offline reopen and hash checks. Record which checks passed before and after snapshot restoration.

For release review, record the outcome and evidence for each row below. Record missing observations as unverified.

| Case | Required evidence |
|---|---|
| Fresh full and lite | Setup logs, shortcuts, association, launcher and full/fallback process paths, manual and four bundled payloads for each type. |
| Full upgrade | Setup log, settings, shortcuts, startup, local links, offline Office Ceiling reopen and unchanged originals after canceled conversion. |
| Completed rollback | Recovery method, prior payload and original project comparisons, prior settings, shortcuts, startup, bundled links and offline reopen. |
| Interrupted recovery | Interruption stage, changed files, setup's recovery result, prior payload and original project comparisons, prior settings, shortcuts, startup, bundled links and offline reopen. |

The CLI runs file operations on copies. Installer behavior, desktop integration and the ability to reopen a project require the VM evidence above. Round 103 uses those observations together with the round 99 guide and round 100 digests.
