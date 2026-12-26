# Disposable branch check

Run from the repository root after joining the branch operations in project_git. The focused check requires Git, Python 3 and a C++17 compiler. On Windows with Clang and the Windows SDK use the following commands.

```powershell
$dir = 'tools/artist126/branch_checks'
$src = @('src/core/core.cpp','src/core/net.cpp','src/core/command_capture.cpp','src/core/project_git_status.cpp','src/core/project_git.cpp')
$src += (Get-ChildItem src/editor/artist126/branch/*.cpp | Where-Object Name -NotMatch '_ui').FullName
clang++ -std=c++17 -D_CRT_SECURE_NO_WARNINGS -Isrc -ffunction-sections "$dir/a126_branch_room.cpp" $src -o "$dir/room.exe" -Xlinker /OPT:REF -lwinhttp -lshell32 -lpsapi -lws2_32 -ladvapi32
if ($LASTEXITCODE -eq 0) { py "$dir/room.py" "$dir/room.exe" }
```

The script creates 67 commits and a cached origin ref entirely inside a temporary directory. No fetch or push runs. It checks topological paging, tracking, stale and cancelled operations, an older room with floor, ceiling and staircase changes, paused sync and fast-forward versus divergent merges. The test drives the installed Git runner and the admission gate. Receiver delivery and scene reload require a separate editor exercise.
