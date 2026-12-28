# SPDX-License-Identifier: GPL-2.0-or-later
# Run from repo root with pwsh, no Unity process.
$ErrorActionPreference = 'Stop'
$editor = 'bridges/unity/com.blendity.livelink/Editor'
Add-Type -Path "$editor/MiniJson.cs","$editor/Photometry.cs"
function Assert-Scalar($kind,$unit,$assumed,$inputValue,$width,$height,$expected) {
    [float]$actual = 0
    $ok = [Blendity.LiveLink.Photometry]::TryIntensity($kind,$unit,$assumed,$inputValue,$width,$height,[ref]$actual)
    if ($null -eq $expected) {
        if ($ok) {throw "Accepted invalid $kind/$unit"}
    } elseif (!$ok -or [math]::Abs($actual-$expected) -gt 0.0001) {throw "Expected $expected got $actual"}
    return $actual
}
$pi = [Math]::PI
$spot = Assert-Scalar 2 2 0 100 1 1 100
if ($spot/4 -ne 25) {throw 'spot reference at two metres'}
$null = Assert-Scalar 0 1 0 900 1 1 900
$null = Assert-Scalar 1 3 0 (400*$pi) 1 1 100
$null = Assert-Scalar 3 3 0 (8*$pi) 2 2 2
$null = Assert-Scalar 4 3 0 ($pi*$pi) 2 2 1
$null = Assert-Scalar 2 0 2 100 1 1 100
$null = Assert-Scalar 4 4 0 100 1 2 $null
$null = Assert-Scalar 2 4 0 100 1 1 $null
$null = Assert-Scalar 2 2 2 100 1 1 $null
$null = Assert-Scalar 1 0 0 100 1 1 $null
$null = Assert-Scalar 0 1 0 ([float]::NaN) 1 1 $null
$null = Assert-Scalar 1 2 0 -1 1 1 $null
$null = Assert-Scalar 3 3 0 1 0 1 $null
'13 photometry cases passed'
