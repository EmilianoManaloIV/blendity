# SPDX-License-Identifier: GPL-2.0-or-later
"""Prepare a sender-only link command using the staged revision's full release build."""
import argparse
from pathlib import Path
from sandbox import read, sha, exact, require, write


def plan(build, scratch):
    stage = read(scratch/"stage.json")
    exact((build/"revision.txt").read_text().strip(), stage["revision"], "release revision")
    exact(sha(scratch/"sender.cpp"), stage["files"]["sender.cpp"], "sender source")
    for path in (build, scratch):
        require(all(c.isalnum() or c in r":/\-_." for c in str(path)), "short build and stage paths")
    obj = build/"build/obj_release"
    objects = [obj/(Path(name.strip('"')).stem+".obj")
               for name in (obj/"sources.rsp").read_text().splitlines() if name.strip()]
    require(objects and len(set(objects)) == len(objects), "release object list")
    for path in objects:
        require(path.is_file(), str(path))
    # Keep toolchain selection, definitions and library resolution. Skip all
    # deployment, source generation and application compilation.
    batch = (build/"build.bat").read_text()
    lines = batch.splitlines()

    def section(start, end):
        first = next(i for i, line in enumerate(lines) if line.startswith(start))
        last = next(i for i, line in enumerate(lines) if i > first and line.startswith(end))
        return lines[first:last]

    link = ["@echo off", "set BLENDITY_INCREMENTAL=0", "set _BLENDITY_INCREMENTAL_PLAN="]
    link += section("setlocal enabledelayedexpansion", 'cd /d "%~dp0"')
    link += [f"cd /d {build} || exit /b 1"]
    link += section(":resolve_libraries", "set OBJ=")
    link += section("set LINKFLAGS=/link /LTCG", "if defined _BLENDITY_INCREMENTAL_PLAN")
    link += [f"cl /c %FLAGS% /I. /Fo{scratch}/sender.obj {scratch}/sender.cpp || exit /b 1",
             f"cl /nologo /Fe:{scratch}/sender.exe {scratch}/sender.obj @{scratch}/objects.rsp "
             "%LINKFLAGS% /STACK:12000000 /SUBSYSTEM:CONSOLE || exit /b 1",
             f'py -3 -B "{Path(__file__).resolve()}" {build} {scratch} --stamp',
             "exit /b %errorlevel%"]
    link += lines[lines.index(":lib"):lines.index(":lib")+7]
    write(scratch/"objects.rsp", "\n".join(map(str, objects))+"\n")
    write(scratch/"link.bat", "\n".join(link).replace("%~dp0", build.as_posix()+"/")+"\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path)
    parser.add_argument("scratch", type=Path)
    parser.add_argument("--stamp", action="store_true")
    args = parser.parse_args()
    build, scratch = args.build.resolve(), args.scratch.resolve()
    if args.stamp:
        revision = (build/"revision.txt").read_text().strip()
        exact(revision, read(scratch/"stage.json")["revision"], "release revision")
        write(scratch/"link.json", dict(build=str(build), revision=revision,
              binary=sha(scratch/"sender.exe")))
    else:
        plan(build, scratch)
