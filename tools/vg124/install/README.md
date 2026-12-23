# Windows upgrade and rollback rehearsal

Hub runs these checks in a disposable Windows account with restorable VM snapshots.
Keep evidence outside the VM. Use scratch projects and Python 3.11 or later.

## Compare a payload

Use the exact build checkout with its original line endings, generated icon and clean distribution.
From the candidate checkout, set $app to the installed directory. Save reports outside both trees.

~~~powershell
py -3 -B tools/vg124/install/test_rehearse.py
if ($LASTEXITCODE) { throw 'Rehearsal tests failed' }
py -3 -B tools/vg124/install/rehearse.py dist/windows $app --type full
if ($LASTEXITCODE) { throw 'Full payload mismatch' }
~~~

The verifier compares files selected by [Inno Setup](../../../packaging/windows/blendity.iss).
It cannot establish build provenance or prove startup. Keep the release workflow's required DLL, data, license and probe checks even when hashes match. Archive the commit, build logs, installer
SHA-256, source and distribution inputs, report, install log and observed process paths.
Investigate extras including stale shaders after a full to lite transition. Preserve unknown files.

## Hub checklist

1. Install the retained full 1.2.3 package. Record its hash, location and shortcut. Check it against
   its own build inputs with the rollback command below. The 1.2.3 source shipped 1.2.1 bridge descriptors.
   Save representative preferences, close Blendity, archive .blendity/prefs.txt and record the settings.
   Keep copies of the old scenes and local bindings. Snapshot app files, registration, shortcuts,
   settings and projects.
2. Upgrade in place with the clean full candidate. Compare the payload before first launch.
   For a per-user installation check the menu entry in PowerShell.

   ~~~powershell
   $link = Join-Path ([Environment]::GetFolderPath('Programs')) 'Blendity.lnk'
   if (!(Test-Path -LiteralPath $link -PathType Leaf)) { throw 'Shortcut missing' }
   $shortcut = (New-Object -ComObject WScript.Shell).CreateShortcut($link)
   if ($shortcut.TargetPath -ne (Join-Path $app 'Blendity.exe') -or $shortcut.Arguments) {
       throw 'Unexpected shortcut target or arguments'
   }
   ~~~

3. Start from the shortcut. Confirm Blendity-full.exe runs from this installation with the saved
   settings intact. Close normally. Start Blendity.exe --no-libs and confirm fallback and settings.
   Separately install lite on a clean snapshot, compare with --type lite and verify normal startup
   without downloaded libraries. Compare preferences after each exit and explain any migration.
4. From the installed editor refresh Unity, Unreal, Godot and Blender in isolated projects or profiles.
   Record loaded paths, advertised versions and capabilities. Verify local bindings after a second
   refresh. Open copies of Northlight Exchange, Cross-Dock Freight and Festival Square. Disconnect
   and reconnect each receiver. Check stable IDs, no duplicated actions and totals of 112 compound
   owners, 1,224 solid boxes, 41 triggers and 24 static mesh assignments. Keep per-scene traces
   and old-peer results. Report unsupported behavior separately.
5. Restore the entire baseline snapshot. Repeat shortcut, preference, launch and scene checks.
   Compare with retained inputs and the original report.

   ~~~powershell
   py -3 -B tools/vg124/install/rehearse.py $oldDist $app --source-root $oldSource --icons-root $oldIcons --type full --rollback
   if ($LASTEXITCODE) { throw 'Baseline mismatch' }
   ~~~

6. Before local update require the reviewed joined revision, clean platform builds, required CI,
   a verified backup and rollback, and matching reports for 1053 native scenes, 1054 live reconnect,
   1055 packaged players, 1056 performance, 1057 accessibility and 1058 baked regions.
   Keep missing evidence pending. Repeat installed checks locally. The owner controls merge and release.
