# SPDX-License-Identifier: GPL-2.0-or-later
# Standalone .NET Framework probe. No project or Unity process required.
$ErrorActionPreference = 'Stop'
$editor = Join-Path $PSScriptRoot '..\..\..\..\bridges\unity\com.blendity.livelink\Editor'
$exe = Join-Path $PSScriptRoot ("receiver-" + [guid]::NewGuid().ToString('N') + '.exe')
try {
    & "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo "/out:$exe" "$PSScriptRoot\Receiver.cs" "$editor\LiveLinkDiscovery.cs" "$editor\LiveLinkStream.cs" "$editor\MiniJson.cs"
    if ($LASTEXITCODE) { throw 'Receiver probe compilation failed' }
    & $exe
    if ($LASTEXITCODE) { throw 'Receiver checks failed' }
} finally {
    if (Test-Path -LiteralPath $exe) { Remove-Item -LiteralPath $exe }
}
