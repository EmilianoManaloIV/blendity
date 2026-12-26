# SPDX-License-Identifier: GPL-2.0-or-later
# Run in fresh pwsh 7.4+ from repository root. Compile only the capture slice
# and Profile, resolving the optional package types within the fixture assembly.
$ErrorActionPreference = 'Stop'
$source = Get-Content -Raw bridges/unity/com.blendity.livelink/Editor/RenderProfiles.cs
$source = $source.Substring(0,$source.IndexOf('internal static bool CanApply')) +
    $source.Substring($source.IndexOf('[Serializable]', $source.IndexOf('static void Release(')))
$source = $source -replace ', Unity.RenderPipelines.(Core|Universal).Runtime"', '"'
Add-Type -TypeDefinition ($source + (Get-Content -Raw "$PSScriptRoot/UnityStub.cs"))

$root = [IO.Directory]::CreateTempSubdirectory('linear1337-').FullName
$camera = [UnityEngine.Camera]::new()
$camera.targetTexture = $original = [UnityEngine.RenderTexture]::new()
[UnityEngine.RenderTexture]::active = $active = [UnityEngine.RenderTexture]::new()
function Assert-Restored {
    if ([UnityEngine.Application]::logMessageReceived -or $camera.targetTexture -ne $original -or [UnityEngine.RenderTexture]::active -ne $active -or
        [UnityEngine.RenderTexture]::live -or [UnityEngine.Texture2D]::live -or
        [UnityEngine.Rendering.CameraCaptureBridge]::GetCaptureActions($camera)) { throw 'Resource leak' }
}
function Assert-Rejected($fault, $expected) {
    [UnityEngine.Rendering.RenderPipeline]::fault = $fault
    try { [Blendity.LiveLink.RenderProfiles]::CaptureLinear($camera,$path,2,2) }
    catch {
        if ($_.Exception.GetBaseException().GetType().Name -notmatch $expected) { throw }
        Assert-Restored
        return
    }
    throw "Accepted $fault"
}
try {
    $path = "$root/old.png"
    [Blendity.LiveLink.RenderProfiles]::Capture($camera,$path,2,2)
    Assert-Restored
    $info = Get-Content -Raw "$path.json" | ConvertFrom-Json
    if ($info.output -ne 'Display PNG' -or $info.image -ne 'old.png' -or
        (Get-ChildItem $root).Count -ne 2) { throw 'Changed display API' }

    $path = "$root/frame.png"
    $raw = "$root/frame.linear.rgb"
    $receipt = "$root/frame.linear.json"
    foreach ($fault in 'display','post','hdr','format','msaa','scale','missing','duplicate','other','stack','debug') {
        Assert-Rejected $fault 'NotSupportedException'
    }
    [UnityEngine.QualitySettings]::activeColorSpace = "Gamma"
    Assert-Rejected gamma NotSupportedException
    [UnityEngine.QualitySettings]::activeColorSpace = "Linear"
    Assert-Rejected log InvalidOperationException
    Assert-Rejected submit InvalidOperationException
    Assert-Rejected short InvalidDataException
    Assert-Rejected nan InvalidDataException
    Assert-Rejected noop InvalidDataException
    Assert-Rejected error InvalidOperationException
    if ((Get-ChildItem $root).Count -ne 2) { throw 'Failed capture persisted' }

    # A directory blocks the final CreateNew after three successful writes.
    [void][IO.Directory]::CreateDirectory($receipt)
    Assert-Rejected rollback 'UnauthorizedAccessException|IOException'
    if ((Get-ChildItem $root).Count -ne 3) { throw 'Partial bundle' }
    [IO.Directory]::Delete($receipt)
    [Blendity.LiveLink.RenderProfiles]::CaptureLinear($camera,$path,2,2)
    Assert-Restored
    $result = Get-Content -Raw $receipt | ConvertFrom-Json
    $bytes = [IO.File]::ReadAllBytes($raw)
    $floats = 0..11 | ForEach-Object { [BitConverter]::ToSingle($bytes,4*$_) }
    if ($bytes.Length -ne 48 -or ($floats -join ',') -ne '6,7,8,9,10,11,-2,1,2,3,4,5') { throw 'Bad RGB' }
    if ($result.locked -ne $false -or $result.display.frame -ne 29 -or $result.linear.frame -ne 31 -or
        $result.display.camera.projection.marker -ne 29 -or $result.linear.camera.projection.marker -ne 31 -or
        $result.linear.nonJitteredProjection.marker -ne 77 -or $result.linear.volumePostExposure -ne 2.25 -or
        $result.linear.volumeStack -ne 'ACES' -or $result.linear.camera.output -ne 'Scene Linear' -or
        $result.linear.camera.image -ne 'frame.linear.rgb' -or $result.linear.postProcessing -ne $false -or
        $result.linear.hdr -ne $true -or $result.display.camera.output -ne 'Display PNG') { throw 'Bad observations' }
    Assert-Rejected collision IOException
    if ($result.sha256 -cne (Get-FileHash $raw).Hash.ToLowerInvariant() -or
        $result.displaySha256 -cne (Get-FileHash $path).Hash.ToLowerInvariant() -or
        $result.displayMetadataSha256 -cne (Get-FileHash "$path.json").Hash.ToLowerInvariant()) { throw 'Bad hashes' }
    'PASS display, 20 refusals, recovery, RGB orientation, observations and hashes (CPU mock)'
}
finally {
    [IO.Directory]::Delete($root, $true)
}
