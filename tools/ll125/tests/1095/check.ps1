# SPDX-License-Identifier: GPL-2.0-or-later
# PowerShell 7. Optional Unity Editor/Data path for offline API diagnostics.
param([string]$Data)
$ErrorActionPreference = 'Stop'
$package = Join-Path $PSScriptRoot '../../../../bridges/unity/com.blendity.livelink'
$src = Get-Content "$package/Editor/NativeBake.cs" -Raw
$start = $src.IndexOf('public static string ImportIssue')
$end = $src.IndexOf('static IEnumerable', $start)
Add-Type ('public class Policy1095 { const string Remedy = " Bake copy."; ' +
    $src.Substring($start, $end - $start) + '}')
foreach ($pipeline in '', 'UniversalRenderPipelineAsset', 'HDRenderPipelineAsset', 'unknown') {
    foreach ($bits in 0..7) {
        $issue = [Policy1095]::ImportIssue($pipeline, ($bits -band 4), ($bits -band 1), ($bits -band 2))
        $accept = ($bits -band 3) -eq 0 -and $pipeline -in '', 'UniversalRenderPipelineAsset'
        if ($accept -ne ($null -eq $issue) -or
            (($bits -band 1) -and $issue -notmatch 'direction') -or
            (($bits -band 2) -and $issue -notmatch 'mask')) { throw "$pipeline flags $bits $issue" }
    }
}
'32 policy cases passed'
if (!$Data) { return }
$defines = @('UNITY_EDITOR','UNITY_2022_3_OR_NEWER')
if ($Data -match '6000\.') { $defines += 'UNITY_2023_1_OR_NEWER','UNITY_6000_0_OR_NEWER' }
$parse = [Microsoft.CodeAnalysis.CSharp.CSharpParseOptions]::Default.WithPreprocessorSymbols([string[]]$defines)
$trees = foreach ($file in (Get-ChildItem "$package/Editor","$package/Runtime",$PSScriptRoot -Recurse -Filter *.cs)) {
    [Microsoft.CodeAnalysis.CSharp.CSharpSyntaxTree]::ParseText(
        [IO.File]::ReadAllText($file.FullName), $parse, $file.Name)
}
$refs = foreach ($dll in (Get-ChildItem "$Data/Managed/UnityEngine/*.dll",
    "$Data/NetStandard/ref/*/netstandard.dll","$Data/NetStandard/compat/*/shims/netstandard/*.dll")) {
    [Microsoft.CodeAnalysis.MetadataReference]::CreateFromFile($dll.FullName)
}
$options = [Microsoft.CodeAnalysis.CSharp.CSharpCompilationOptions]::new(
    [Microsoft.CodeAnalysis.OutputKind]::DynamicallyLinkedLibrary)
$analysis = [Microsoft.CodeAnalysis.CSharp.CSharpCompilation]::Create('Offline',
    [Microsoft.CodeAnalysis.SyntaxTree[]]$trees, [Microsoft.CodeAnalysis.MetadataReference[]]$refs, $options)
$issues = $analysis.GetDiagnostics() | Where-Object { $_.Severity -eq 'Error' }
if ($issues) { $issues | ForEach-Object { $_.ToString() }; throw 'C# diagnostics failed' }
"Unity API diagnostics passed for $Data"
