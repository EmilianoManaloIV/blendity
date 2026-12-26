# SPDX-License-Identifier: GPL-2.0-or-later
# Run with pwsh on a Windows host with both Hub editors installed. No editor launches.
$ErrorActionPreference = 'Stop'
$unity6 = 'UNITY_2023_1_OR_NEWER,UNITY_6000_0_OR_NEWER'
$entity = "$unity6,UNITY_6000_5_OR_NEWER"
$cases = @{
    '2022.3.22f1' = ''
    '6000.4.0f1/Editor/Data' = $unity6
    '6000.5.0f1' = $entity
    'C:\Unity\6000.10.0f1\Editor' = $entity
}
foreach ($path in $cases.Keys) {
    $actual = (& "$PSScriptRoot/unity_version_symbols.ps1" $path) -join ','
    if ($actual -cne $cases[$path]) { throw "Unexpected symbols for $path [$actual]" }
}
'4 version cases passed'
& "$PSScriptRoot/1095/check.ps1"
foreach ($version in '2022.3.22f1','6000.6.7f1') {
    $editor = "C:/Program Files/Unity/Hub/Editor/$version/Editor"
    & "$PSScriptRoot/1095/check.ps1" -Data "$editor/Data"
    & "$PSScriptRoot/1096/check.ps1" -Editor $editor
}
& "$PSScriptRoot/1098/api.ps1"
