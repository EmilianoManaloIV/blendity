# SPDX-License-Identifier: GPL-2.0-or-later
# Read installation metadata only. Never invoke an editor, even to ask its version.
param(
    [string]$Programs = $env:ProgramFiles,
    [string]$Portable = "$HOME/Downloads/Software Installations"
)
$ErrorActionPreference = 'Stop'
$patterns = [ordered]@{
    unity = "$Programs/Unity/Hub/Editor/*/Editor/Unity.exe"
    unreal = "$Programs/Epic Games/UE_*/Engine/Binaries/Win64/UnrealEditor.exe"
    godot = @("$Portable/Godot*.exe", "$Portable/Godot*/Godot*.exe")
    blender = "$Programs/Blender Foundation/Blender */blender.exe"
}
$inventory = [ordered]@{}
foreach ($engine in $patterns.Keys) {
    $inventory[$engine] = @(foreach ($file in (Get-ChildItem -Path $patterns[$engine] -File -ErrorAction SilentlyContinue |
            Sort-Object FullName -Unique)) {
        if ($file.Name -like '*_console.exe') { continue }
        $product = $file.VersionInfo.ProductVersion
        $version = $product
        if ($engine -eq 'unreal') {
            $build = Join-Path $file.DirectoryName '../../Build/Build.version'
            if (Test-Path -LiteralPath $build -PathType Leaf) {
                $meta = Get-Content -LiteralPath $build -Raw | ConvertFrom-Json
                if ($product -like "*-CL-$($meta.Changelist)") {
                    $version = "$($meta.MajorVersion).$($meta.MinorVersion).$($meta.PatchVersion)-CL-$($meta.Changelist)"
                }
            }
        }
        if ($engine -eq 'blender') {
            $installed = Get-ItemProperty 'HKLM:/SOFTWARE/Microsoft/Windows/CurrentVersion/Uninstall/*' |
                Where-Object { $_.DisplayName -eq 'Blender' -and $_.InstallLocation -and
                    $_.InstallLocation.TrimEnd('\') -eq $file.DirectoryName -and $_.DisplayVersion -like "$product.*" }
            if (@($installed).Count -eq 1) { $version = $installed.DisplayVersion }
        }
        $row = [ordered]@{path = $file.FullName; product = $product; version = $version}
        if ($engine -in 'godot', 'unreal') {
            $name = if ($engine -eq 'godot') { $file.BaseName + '_console.exe' } else { 'UnrealEditor-Cmd.exe' }
            $companion = Get-Item -LiteralPath (Join-Path $file.DirectoryName $name) -ErrorAction SilentlyContinue
            $row.console = $null
            if ($companion -and $product -and $companion.VersionInfo.ProductVersion -eq $product) {
                $row.console = $companion.FullName
            }
        }
        $row
    })
}
$inventory | ConvertTo-Json -Depth 4
