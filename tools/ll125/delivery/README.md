# Windows rehearsal for 1.2.5

Hub runs this in a disposable Windows VM with a restorable copy of the actual
1.2.4 installation, profile, registry, shortcuts and scratch projects. Preserve the
previous installer separately. Save logs and hashes outside the snapshot. Use
PowerShell 7 and Python 3.11+. Stop on any failure. Keep the candidate checkout,
line endings, icons and distribution identical to those used for packaging.

## Record the baseline

Set $app to the absolute installation directory, $previous to the retained
installer and $evidence to a fresh external evidence directory. Record the actual
installed version, provenance and setup hash separately. A snapshot verifies
file contents, including uninstaller records, independent of how they were built.
It requires the corrected 1.2.4 descriptors. Investigate any discrepancy before
continuing. Record preferences, local overrides and file associations.

~~~powershell
$ErrorActionPreference = 'Stop'
$delivery = 'tools/ll125/delivery'
$link = Join-Path ([Environment]::GetFolderPath('Programs')) 'Blendity.lnk'
function Invoke-DeliveryCheck {
    py -3 -B "$delivery/check.py" @args
    if ($LASTEXITCODE) { throw 'Delivery check failed' }
}
& "$delivery/shortcut.ps1" -App $app
Invoke-DeliveryCheck snapshot $app $previous $link > "$evidence/before.json"
~~~

## Test the candidate

1. On the reviewed joined commit, follow the clean Windows build and ISCC
   commands in .github/workflows/release.yml. Retain both executable builds,
   probe output, installer hash and build logs. ADR 0033 uses one installer
   with /TYPE=full and /TYPE=lite. Require 1139 metadata validation and hashes
   for all five bridge archives from the same clean source using
   py -3 -B tools/package_bridges.py --joined --out dist/bridges.
2. Before any upgrade, verify the backup is readable and review custom files.
   Never run lite over an existing tree during this procedure. The installer
   removes root DLLs and datafiles when deselecting libraries. Keep custom
   files in the baseline and use an empty destination for the clean branches.
   In separate VM branches test clean full, clean lite and in-place full upgrade
   from the baseline. Record the installer log and verify before launching.
   Set $branchName to clean-full, clean-lite or upgrade. For upgrade,
   baseline-only files must survive unchanged. Only after independently
   confirming a retired package file from the old build inventory, append
   --retired and its exact relative slash path to the upgrade command for
   each approved removal. Archive those decisions. Stop for local edits
   colliding with candidate paths before running setup.

~~~powershell
switch ($branchName) {
    clean-full { Invoke-DeliveryCheck payload dist/windows $app --type full > "$evidence/full.json" }
    clean-lite { Invoke-DeliveryCheck payload dist/windows $app --type lite > "$evidence/lite.json" }
    upgrade {
        Invoke-DeliveryCheck payload dist/windows $app --type full --baseline "$evidence/before.json" > "$evidence/upgrade.json"
    }
    default { throw 'Unknown branch' }
}
& "$delivery/shortcut.ps1" -App $app
~~~

3. Inspect every extra or mismatch. Preserve unknown files. Payload comparison
   requires one Inno uninstaller pair but excludes generated contents.
   Rollback compares their bytes too.
4. Launch from Start, check the running image path (full hands off to
   Blendity-full.exe), then close normally. Run Blendity.exe --no-libs and
   verify fallback and saved preferences. Test clean lite offline without
   downloaded libraries. Reopen copied old projects and check bindings,
   undo, save and reopen. Check the .scene association.
5. Refresh bridges in isolated Unity, Unreal, Godot and Blender projects.
   Record paths, loaded IDs, versions, local overrides and older external
   plugins separately. Run the mansion with all four connected, reconnect,
   export the manifest and save matched captures and receiver traces.

## Recover and decide

Exercise interrupted setup in another VM branch. After each upgrade or
interruption restore the whole original snapshot, including the profile and
registry. Before first launch compare all files and inspect the shortcut again.

~~~powershell
Invoke-DeliveryCheck restore $app $previous $link "$evidence/before.json"
& "$delivery/shortcut.ps1" -App $app
~~~

Repeat launch, preferences, association, reopen and live checks on restoration.
The file checker cannot establish registry, executable version, ACLs or behavior.
Attach rollback evidence to the 1141 candidate. Require independent review
and a zero exit with qualified status from tools/ll125/qualification/qualify.py
for the exact joined revision and package hashes. Inspect the evidence manually.
Hub handles the draft and any authorized local deployment, repeating installed
checks and live smoke. Missing hard gates block promotion. Owner controls merge
and release.
