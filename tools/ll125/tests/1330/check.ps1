# SPDX-License-Identifier: GPL-2.0-or-later
# PowerShell 7. Exercise the real group handling and Undo subscription without an editor.
param([switch]$Baseline)
$ErrorActionPreference = 'Stop'
$editor = Join-Path $PSScriptRoot '../../../../bridges/unity/com.blendity.livelink/Editor'
$bulk = Get-Content "$editor/LiveLinkBulk.cs" -Raw
if ($Baseline) {
    $bulk = (git show 786c8b7e3:bridges/unity/com.blendity.livelink/Editor/LiveLinkBulk.cs) -join "`n"
}
function Get-Section($first, $after) {
    $i = $bulk.IndexOf($first)
    $j = $bulk.IndexOf($after, $i)
    if ($i -lt 0 -or $j -le $i) { throw "Missing receiver section $first" }
    $bulk.Substring($i, $j - $i)
}
$code = Get-Content "$PSScriptRoot/Rollback.cs" -Raw
$code = $code.Replace('// WATCH', (Get-Section 'bool undoWatching' '// A full sync'))
$code = $code.Replace('// APPLY', (Get-Section 'static void RequireBulk' '// Validate ownership'))
$code = $code.Replace('// GUARD', (Get-Section 'int index = renderer.lightmapIndex;' 'if (next.TryGetValue(id, out var target)'))
Add-Type ((Get-Content "$editor/MiniJson.cs" -Raw) + $code)
[Blendity.LiveLink.LiveLinkApplier]::Check()
