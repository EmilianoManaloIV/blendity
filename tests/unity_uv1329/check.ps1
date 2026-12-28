# SPDX-License-Identifier: GPL-2.0-or-later
# Run in a fresh process with pwsh -NoProfile -File tests/unity_uv1329/check.ps1
#Requires -Version 7
$ErrorActionPreference = 'Stop'
$editor = "$PSScriptRoot/../../bridges/unity/com.blendity.livelink/Editor"
Add-Type -Path "$editor/MiniJson.cs","$editor/GlbReader.cs"

# Each primitive shares triangle data but selects its own UV0 accessor (-1 omits it).
function Read-Triangles([int[]]$Uv0, [switch]$Chart) {
    $primitives = @(
        for ($i = 0; $i -lt $Uv0.Length; $i++) {
            $attributes = @{ POSITION = 0 }
            if ($Uv0[$i] -ge 0) { $attributes.TEXCOORD_0 = $Uv0[$i] }
            if ($Chart) { $attributes.TEXCOORD_1 = 4 }
            @{ attributes = $attributes; indices = 1; extras = @{ slot = 5 - $i } }
        }
    )
    $doc = @{
        asset = @{ version = '2.0' }
        meshes = @(@{ primitives = $primitives })
        buffers = @(@{ byteLength = 120 })
        bufferViews = @()
        accessors = @()
    }
    $bin = [IO.BinaryWriter]::new([IO.MemoryStream]::new())
    function Add-Channel($Type, [Array]$Data) {
        $size = [Buffer]::ByteLength($Data)
        $doc.accessors += @{
            bufferView = $doc.bufferViews.Length
            componentType = if ($Data -is [float[]]) { 5126 } else { 5125 }
            count = 3
            type = $Type
        }
        $doc.bufferViews += @{ buffer = 0; byteOffset = $bin.BaseStream.Length; byteLength = $size }
        foreach ($value in $Data) { $bin.Write($value) }
    }
    Add-Channel VEC3 ([float[]](0,0,0, 1,0,0, 0,1,0))
    Add-Channel SCALAR ([uint32[]](0,1,2))
    Add-Channel VEC2 ([float[]](0,1, 0,1, 0,1))
    Add-Channel VEC2 ([float[]](0,0, 0.25,0.75, 1,1))
    Add-Channel VEC2 ([float[]](0,0.25, 1,0.5, 0,1))

    $json = ConvertTo-Json $doc -Depth 10 -Compress
    $json = [Text.Encoding]::UTF8.GetBytes($json.PadRight(($json.Length + 3) -band -4))
    $glb = [IO.BinaryWriter]::new([IO.MemoryStream]::new())
    $glb.Write(0x46546C67)
    $glb.Write(2)
    $glb.Write([int](28 + $json.Length + $bin.BaseStream.Length))
    $glb.Write($json.Length)
    $glb.Write(0x4E4F534A)
    $glb.Write($json)
    $glb.Write([int]$bin.BaseStream.Length)
    $glb.Write(0x004E4942)
    $glb.Write($bin.BaseStream.ToArray())
    [Blendity.LiveLink.GlbReader]::ReadMesh($glb.BaseStream.ToArray())
}

$failures = [Collections.Generic.List[string]]::new()
function Assert-Values($Name, $Actual, $Expected) {
    if ([Collections.StructuralComparisons]::StructuralEqualityComparer.Equals([float[]]$Actual, [float[]]$Expected)) {
        "PASS $Name"
    } else {
        $failures.Add($Name)
        "FAIL $Name expected [$Expected] got [$Actual]"
    }
}

$plain = Read-Triangles -Uv0 -1
$baked = Read-Triangles -Uv0 2 -Chart
Assert-Values 'Synthetic UV0 is Unity zero' $baked.Uvs (0,0, 0,0, 0,0)
Assert-Values 'Uncharted mesh matches baked UV0' $plain.Uvs $baked.Uvs
Assert-Values 'Lightmap chart survives V conversion' $baked.LightmapUvs (0,0.75, 1,0.5, 0,0)
$mixed = Read-Triangles -Uv0 3,-1 -Chart
Assert-Values 'Authored UVs followed by missing UVs' $mixed.Uvs (0,1, 0.25,0.25, 1,0, 0,0, 0,0, 0,0)
Assert-Values 'Both charts retained' $mixed.LightmapUvs (0,0.75, 1,0.5, 0,0, 0,0.75, 1,0.5, 0,0)
Assert-Values 'Material slots retained' $mixed.Slots (5,4)
Assert-Values 'First triangle winding' $mixed.Submeshes[0] (0,2,1)
Assert-Values 'Second triangle winding and offset' $mixed.Submeshes[1] (3,5,4)
try {
    Read-Triangles -Uv0 0 -Chart
    throw 'Accepted VEC3 as UV0'
} catch [FormatException] {
    if ($_.Exception.GetBaseException().Message -ne 'Invalid shape for TEXCOORD_0') { throw }
    'PASS Reject malformed UV0'
}
if ($failures.Count) { throw "UV checks failed for $failures" }
