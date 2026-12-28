# SPDX-License-Identifier: GPL-2.0-or-later
# In-memory CPU fixture. No editor, installed project or network access.
$ErrorActionPreference = "Stop"
$editor = Join-Path $PSScriptRoot "../../../../bridges/unity/com.blendity.livelink/Editor"
$source = Get-Content (Join-Path $editor SurfaceProfiles.cs) -Raw
$json = Get-Content (Join-Path $editor MiniJson.cs) -Raw
$stub = Get-Content (Join-Path $PSScriptRoot Fixture.cs.txt) -Raw
Add-Type -TypeDefinition ("using System.Globalization; using System.Text;`n" + $source +
    $json.Substring($json.IndexOf("namespace Blendity")) + $stub)
[Blendity.LiveLink.LiveLinkApplier]::Check()
