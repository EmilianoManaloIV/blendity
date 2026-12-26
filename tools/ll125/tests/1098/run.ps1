# SPDX-License-Identifier: GPL-2.0-or-later
# Run once in a fresh PowerShell 7 process. No Unity installation needed.
$ErrorActionPreference = 'Stop'
$runtime = Join-Path $PSScriptRoot '../../../../bridges/unity/com.blendity.livelink/Runtime'
Add-Type -Path @(
    "$runtime/VolumeAdapters.cs"
    "$runtime/VolumeChannels.cs"
    "$PSScriptRoot/Fixture.cs"
)
[Blendity.LiveLink.Fixture]::Run()
