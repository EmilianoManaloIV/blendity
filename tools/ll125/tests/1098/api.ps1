# SPDX-License-Identifier: GPL-2.0-or-later
# PowerShell 7, static diagnostics against installed reference assemblies only.
# Combined source check, no Unity assembly boundaries, editor launch or emitted binary.
$root = Resolve-Path "$PSScriptRoot/../../../.."
$ErrorActionPreference='Stop'
Add-Type -Path "$PSHOME/Microsoft.CodeAnalysis.dll","$PSHOME/Microsoft.CodeAnalysis.CSharp.dll"
$u="$root/bridges/unity/com.blendity.livelink"
$failed = $false
foreach ($version in '2022.3.22f1','6000.6.7f1') {
$d="C:/Program Files/Unity/Hub/Editor/$version/Editor/Data"
$files=Get-ChildItem "$u/Runtime","$u/Editor" -Recurse -Filter '*.cs'
$symbols=@('UNITY_EDITOR'); if ($version.StartsWith('6')) { $symbols+='UNITY_6000_0_OR_NEWER','UNITY_2023_1_OR_NEWER' }
$options=[Microsoft.CodeAnalysis.CSharp.CSharpParseOptions]::Default.WithPreprocessorSymbols([string[]]$symbols)
$trees=[Microsoft.CodeAnalysis.SyntaxTree[]]@($files | ForEach-Object { [Microsoft.CodeAnalysis.CSharp.CSharpSyntaxTree]::ParseText([IO.File]::ReadAllText($_.FullName),$options,$_.Name) })
$refs=[Microsoft.CodeAnalysis.MetadataReference[]]@(Get-ChildItem "$d/NetStandard/ref/*/netstandard.dll","$d/Managed/UnityEngine/*.dll","$d/Managed/Newtonsoft.Json.dll" | ForEach-Object { [Microsoft.CodeAnalysis.MetadataReference]::CreateFromFile($_.FullName) })
$c=[Microsoft.CodeAnalysis.CSharp.CSharpCompilation]::Create('Fixture',$trees,$refs,[Microsoft.CodeAnalysis.CSharp.CSharpCompilationOptions]::new([Microsoft.CodeAnalysis.OutputKind]::DynamicallyLinkedLibrary))
$issues=$c.GetDiagnostics() | Where-Object Severity -eq Error
"$version $($trees.Count) files $($issues.Count) errors"; $issues | ForEach-Object ToString
if ($issues) { $failed = $true }
}
if ($failed) { throw 'Unity API diagnostics failed' }
