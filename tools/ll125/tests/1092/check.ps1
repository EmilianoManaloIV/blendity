# SPDX-License-Identifier: GPL-2.0-or-later
$ErrorActionPreference = "Stop"
$editor = "$PSScriptRoot/../../../../bridges/unity/com.blendity.livelink/Editor"
Add-Type -Path "$editor/MiniJson.cs","$editor/GlbReader.cs","$PSScriptRoot/Mesh1092.cs"
[Mesh1092]::Run()
[Convert]::ToHexString([Security.Cryptography.SHA256]::HashData([Mesh1092]::Fixture("", $true)))
"1092 reader passed"
