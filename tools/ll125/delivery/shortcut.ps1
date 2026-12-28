# SPDX-License-Identifier: GPL-2.0-or-later
# Read the per-user Start Menu entry without launching or saving it.
param([Parameter(Mandatory)][string]$App)
$ErrorActionPreference = 'Stop'
$link = Join-Path ([Environment]::GetFolderPath('Programs')) 'Blendity.lnk'
$target = Join-Path $App 'Blendity.exe'
foreach ($path in @($link, $target)) {
    if (!(Test-Path -LiteralPath $path -PathType Leaf)) { throw "Missing $path" }
}
$shortcut = (New-Object -ComObject WScript.Shell).CreateShortcut($link)
if ($shortcut.TargetPath -ne (Get-Item -LiteralPath $target).FullName -or $shortcut.Arguments) {
    throw "Unexpected shortcut target or arguments at $link"
}
$shortcut.TargetPath
