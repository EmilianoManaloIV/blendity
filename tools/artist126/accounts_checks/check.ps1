# SPDX-License-Identifier: GPL-2.0-or-later
# Run from the worktree with Windows clang++ and the Visual Studio SDK.
$ErrorActionPreference = "Stop"
$out = "build/accounts"
New-Item -ItemType Directory -Force $out | Out-Null
$flags = @("-std=c++17", "-D_CRT_SECURE_NO_WARNINGS", "-ffunction-sections", "-Isrc")
$sources = @("src/core/core.cpp", "src/core/command_capture.cpp", "src/core/project_github.cpp",
             "src/core/project_git_status.cpp", "tests/test_project_github.cpp", "$PSScriptRoot/main.cpp")
$sources += (Get-ChildItem src/editor/artist126/accounts,tests/artist126/accounts -Filter "a126_accounts_*.cpp").FullName
& clang++ @flags -DA126_ACCOUNTS_SERVICE_ONLY @sources -o "$out/check.exe" -Xlinker /OPT:REF -lshell32 -lpsapi
if ($LASTEXITCODE) { throw "Accounts test compilation failed" }
$variables = @("BLENDITY_TEST_DIR", "BLENDITY_PROJECT", "BLENDITY_TRASH", "BLENDITY_PREFS_DIR",
               "BLENDITY_TEST_FILTER", "BLENDITY_TEST_RANGE", "BLENDITY_TEST_ALSO")
$before = @{}
foreach ($key in $variables) { $before[$key] = [Environment]::GetEnvironmentVariable($key) }
try {
  $env:BLENDITY_TEST_DIR = Join-Path (Resolve-Path $out) ([Guid]::NewGuid().ToString())
  $env:BLENDITY_PROJECT = Join-Path $env:BLENDITY_TEST_DIR "project"
  $env:BLENDITY_TRASH = Join-Path $env:BLENDITY_TEST_DIR "trash"
  $env:BLENDITY_PREFS_DIR = Join-Path $env:BLENDITY_TEST_DIR "preferences"
  $env:BLENDITY_TEST_FILTER = $env:BLENDITY_TEST_RANGE = $env:BLENDITY_TEST_ALSO = $null
  & "$out/check.exe"
  if ($LASTEXITCODE) { throw "Accounts tests failed" }
} finally {
  foreach ($key in $variables) { [Environment]::SetEnvironmentVariable($key, $before[$key]) }
}
& clang++ @flags -fsyntax-only src/editor/version_control_github.cpp
if ($LASTEXITCODE) { throw "GitHub panel compilation failed" }
