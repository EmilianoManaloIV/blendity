# SPDX-License-Identifier: GPL-2.0-or-later
# Run from the worktree root in a dedicated PowerShell process with clang++ on PATH.
$ErrorActionPreference = "Stop"
$dir = New-Item -ItemType Directory -Force "build/assets/$PID"
$env:BLENDITY_PROJECT = (New-Item -ItemType Directory -Force "$dir/project").FullName
$env:BLENDITY_TRASH = (New-Item -ItemType Directory -Force "$dir/trash").FullName
$env:BLENDITY_TEST_FILTER = $env:BLENDITY_TEST_RANGE = $env:BLENDITY_TEST_ALSO = $null
$flags = @("-std=c++17", "-D_CRT_SECURE_NO_WARNINGS", "-Isrc")
clang++ @flags -x c++-header tests/test_common.h -o "$dir/common.pch"
if ($LASTEXITCODE) { exit $LASTEXITCODE }
$objects = foreach ($source in Get-ChildItem tests/artist126/assets/*.cpp) {
    $obj = "$dir/$($source.BaseName).obj"
    clang++ @flags -include-pch "$dir/common.pch" -c $source.FullName -o $obj
    if ($LASTEXITCODE) { exit $LASTEXITCODE }
    $obj
}
$sources = (Get-ChildItem src/editor/artist126/assets/*.cpp).FullName
clang++ @flags @sources @objects tools/artist126/assets_checks/main.cpp -o "$dir/check.exe"
if ($LASTEXITCODE) { exit $LASTEXITCODE }
& "$dir/check.exe"
exit $LASTEXITCODE
