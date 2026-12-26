# SPDX-License-Identifier: GPL-2.0-or-later
# PowerShell 7. Compile the receiver's binding, successful commit tail and
# exact signature against small in-memory substitutes for Unity objects.
$ErrorActionPreference = 'Stop'
$editor = Join-Path $PSScriptRoot '../../../../bridges/unity/com.blendity.livelink/Editor'
$light = Get-Content "$editor/LiveLinkLightmaps.cs" -Raw
$bulk = Get-Content "$editor/LiveLinkBulk.cs" -Raw
function Get-Section($source, $first, $after) {
    $i = $source.IndexOf($first)
    $j = $source.IndexOf($after, $i)
    if ($i -lt 0 -or $j -le $i) { throw "Missing receiver section $first" }
    $source.Substring($i, $j - $i)
}
$code = Get-Content "$PSScriptRoot/Ownership.cs" -Raw
# The paired receiver validates scope and defers page replacement. Compile
# its actual owner checks while retaining the original legacy-only fixture.
$applier = Get-Content "$editor/LiveLinkApplier.cs" -Raw
if ($applier.Contains('static long SceneNumber(')) {
    $owners = Get-Section $applier 'void CheckOwner(' 'void CheckSceneTarget('
    $limit = Get-Section $applier 'const long MaxSceneId' ';'
    $code = $code.Replace('// OWNER CHECKS', "$limit;`n$owners")
    $code = "#define PAIRED`n" + (Get-Content "$editor/MiniJson.cs" -Raw) + $code
} else {
    $code = (Get-Content "$editor/MiniJson.cs" -Raw) + $code
}
$code = $code.Replace('// BIND', (Get-Section $light 'void BindPage(' 'static bool ValidChart('))
$code = $code.Replace('// SIGNATURE', (Get-Section $light 'static string GeometrySignature(' 'static bool CanInstall('))
$tail = $bulk.Substring(0, $bulk.IndexOf('charts = next;') + 'charts = next;'.Length)
$code = $code.Replace('// COMMIT', $tail.Substring($tail.LastIndexOf('foreach (long id in touched)')))
Add-Type $code
[Blendity.LiveLink.Ownership]::Check()
