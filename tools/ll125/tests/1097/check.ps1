# SPDX-License-Identifier: GPL-2.0-or-later
# Run in a fresh PowerShell 7 process. Only local, in-memory C# compilation.
$ErrorActionPreference = 'Stop'
$editor = Join-Path $PSScriptRoot '../../../../bridges/unity/com.blendity.livelink/Editor'
$paths = @("$editor/MiniJson.cs", "$editor/LiveLinkStream.cs", "$editor/ReturnEdits.cs",
           "$PSScriptRoot/Doubles.cs", "$PSScriptRoot/Checks.cs")
Add-Type -Path $paths -CompilerOptions '/define:UNITY_EDITOR'
[Blendity.LiveLink.LiveLinkApplier]::RunChecks()
