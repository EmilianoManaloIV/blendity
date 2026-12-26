# SPDX-License-Identifier: GPL-2.0-or-later
# In-memory Roslyn diagnostics only, no output assembly or Unity process.
param([string]$Data,[string]$Integration='.')
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName Microsoft.CodeAnalysis.CSharp
$root = 'bridges/unity/com.blendity.livelink'
$refs = [Collections.Generic.List[Microsoft.CodeAnalysis.MetadataReference]]::new()
foreach ($file in Get-ChildItem "$Data/Managed/UnityEngine/*.dll","$Data/NetStandard/ref/2.1.0/netstandard.dll") {
    $refs.Add([Microsoft.CodeAnalysis.MetadataReference]::CreateFromFile($file.FullName))
}
$trees = [Collections.Generic.List[Microsoft.CodeAnalysis.SyntaxTree]]::new()
$defs = "#define UNITY_EDITOR`n#define UNITY_2022_3_OR_NEWER`n"
if ($Data -match '6000') { $defs += "#define UNITY_2023_1_OR_NEWER`n#define UNITY_6000_0_OR_NEWER`n" }
if ($Data -match '6000\.[56]') { $defs += "#define UNITY_6000_5_OR_NEWER`n" }
foreach ($file in Get-ChildItem "$root/Editor/*.cs","$root/Runtime/*.cs","tools/ll125/tests/1094/*.cs") {
    $path = $file.FullName
    if ($file.Name -in 'LiveLinkApplier.cs','LiveLinkClient.cs','LiveLinkStream.cs','LiveLinkWindow.cs') {
        $path = "$Integration/$root/Editor/$($file.Name)"
    }
    $trees.Add([Microsoft.CodeAnalysis.CSharp.CSharpSyntaxTree]::ParseText($defs+(Get-Content $path -Raw),$null,$file.Name))
}
$options = [Microsoft.CodeAnalysis.CSharp.CSharpCompilationOptions]::new([Microsoft.CodeAnalysis.OutputKind]::DynamicallyLinkedLibrary)
$check = [Microsoft.CodeAnalysis.CSharp.CSharpCompilation]::Create("Bridge",$trees,$refs,$options)
$issues = @($check.GetDiagnostics() | Where-Object Severity -eq Error)
$issues | Select-Object -First 10 | ForEach-Object { $_.ToString() }
if ($issues.Count) { throw "$($issues.Count) errors" }
"Clean diagnostics for $($trees.Count) sources against $Data"
