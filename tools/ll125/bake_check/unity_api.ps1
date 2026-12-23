# SPDX-License-Identifier: GPL-2.0-or-later
# PowerShell 7, in-memory diagnostics using installed Unity managed reference assemblies.
param([Parameter(Mandatory)][string]$Data)
$ErrorActionPreference = 'Stop'
$defines = @('UNITY_EDITOR','UNITY_2022_3_OR_NEWER')
if ($Data -match '6000\.([0-9]+)\.') {
    $defines += 'UNITY_2023_1_OR_NEWER','UNITY_6000_0_OR_NEWER'
    if ([int]$Matches[1] -ge 5) { $defines += 'UNITY_6000_5_OR_NEWER' }
}
$package = Join-Path $PSScriptRoot '../../../bridges/unity/com.blendity.livelink'
$files = Get-ChildItem "$package/Editor","$package/Runtime" -Recurse -Filter *.cs
$files += Get-Item "$PSScriptRoot/BakeProbe1131.cs","$PSScriptRoot/../tests/1095/AtlasSmoke1095.cs"
$parse = [Microsoft.CodeAnalysis.CSharp.CSharpParseOptions]::Default.WithPreprocessorSymbols([string[]]$defines)
$trees = foreach ($file in $files) {
    [Microsoft.CodeAnalysis.CSharp.CSharpSyntaxTree]::ParseText(
        [IO.File]::ReadAllText($file.FullName), $parse, $file.Name)
}
$refs = foreach ($dll in (Get-ChildItem "$Data/Managed/UnityEngine/*.dll",
    "$Data/NetStandard/ref/*/netstandard.dll","$Data/NetStandard/compat/*/shims/netstandard/*.dll")) {
    [Microsoft.CodeAnalysis.MetadataReference]::CreateFromFile($dll.FullName)
}
$options = [Microsoft.CodeAnalysis.CSharp.CSharpCompilationOptions]::new(
    [Microsoft.CodeAnalysis.OutputKind]::DynamicallyLinkedLibrary)
$analysis = [Microsoft.CodeAnalysis.CSharp.CSharpCompilation]::Create('Probe1131',
    [Microsoft.CodeAnalysis.SyntaxTree[]]$trees, [Microsoft.CodeAnalysis.MetadataReference[]]$refs, $options)
$issues = $analysis.GetDiagnostics() | Where-Object Severity -eq Error
if ($issues) { $issues | ForEach-Object { $_.ToString() }; throw 'C# diagnostics failed' }
"Probe diagnostics passed for $Data"
