# SPDX-License-Identifier: GPL-2.0-or-later
# Isolated CPU check. No Unity process or optional rendering packages.
param([string]$Editor = 'C:/Program Files/Unity/Hub/Editor/2022.3.22f1/Editor')
$ErrorActionPreference = 'Stop'
$package = Resolve-Path "$PSScriptRoot/../../../../bridges/unity/com.blendity.livelink"
$compiler = Get-ChildItem "$env:ProgramFiles/dotnet/sdk/*/Roslyn/bincore/csc.dll" | Select-Object -Last 1
$refs = Get-ChildItem "$Editor/Data/Managed/UnityEngine/Unity*.dll", "$Editor/Data/MonoBleedingEdge/lib/mono/4.5/mscorlib.dll", "$Editor/Data/MonoBleedingEdge/lib/mono/4.5/System.dll", "$Editor/Data/MonoBleedingEdge/lib/mono/4.5/System.Core.dll", "$Editor/Data/MonoBleedingEdge/lib/mono/4.5/Facades/netstandard.dll"
$sources = Get-ChildItem "$package/Runtime","$package/Editor" -Filter *.cs -Recurse
$dir = Join-Path $PSScriptRoot ([guid]::NewGuid().ToString())
New-Item -ItemType Directory $dir | Out-Null
try {
    $argsList = @('-nologo','-nostdlib','-target:library','-define:UNITY_EDITOR,UNITY_2022_3_OR_NEWER',"-out:$dir/check.dll")
    $symbols = @(& "$PSScriptRoot/../unity_version_symbols.ps1" $Editor)
    if ($symbols) { $argsList += '-define:' + ($symbols -join ',') }
    $argsList += $refs | ForEach-Object { '-r:"' + $_.FullName + '"' }
    $argsList += $sources.FullName
    $argsList += '"' + "$PSScriptRoot/Check1096.cs" + '"'
    $argsList | Set-Content "$dir/check.rsp" -Encoding ascii
    dotnet $compiler.FullName "@$dir/check.rsp"
    if ($LASTEXITCODE) { throw 'Package compilation failed' }
    # Exercise the production file writer without loading the engine.
    $source = Get-Content "$package/Editor/RenderProfiles.cs" -Raw
    $method = $source.Substring($source.IndexOf('internal static void SavePair'))
    $method = $method.Substring(0, $method.LastIndexOf('    }')).Replace('internal static','public static')
    Add-Type -TypeDefinition ("using System.IO; public class Pair1096 {" + $method + "}")
    $path = "$dir/test.png"
    $json = "$path.json"
    [Pair1096]::SavePair($path, [byte[]](1,2), 'original')
    if ((Get-Content $json -Raw) -ne 'original') { throw 'Missing observations' }
    Remove-Item -LiteralPath $path
    $failed = $false
    try { [Pair1096]::SavePair($path, [byte[]](3), 'replacement') }
    catch [System.IO.IOException] { $failed = $true }
    if (!$failed -or (Test-Path $path) -or (Get-Content $json -Raw) -ne 'original') {
        throw 'Did not roll back a conflicting export'
    }
    Remove-Item -LiteralPath $json
    [Pair1096]::SavePair($path, [byte[]](4), 'retry')
    if ((Get-Content $json -Raw) -ne 'retry') { throw 'Retry failed' }
    Write-Output "PASS $Editor without SRP references, write, conflict rollback, retry"
} finally {
    Remove-Item -LiteralPath "$dir/test.png","$dir/test.png.json" -ErrorAction SilentlyContinue
    Remove-Item -LiteralPath "$dir/check.rsp","$dir/check.dll" -ErrorAction SilentlyContinue
    Remove-Item -LiteralPath $dir
}
