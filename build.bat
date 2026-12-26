@echo off
rem Blendity - Windows build without CMake. Needs only Visual Studio (or Build Tools) with C++.
rem Usage: build.bat [release|debug] [app|stress|tests|check|all|installer]
rem   all: the editor, the stress tests and the unit tests from one compile (round 492, ADR 0133: every source once,
rem   the three linked from the same objects; it compiled everything three times before).
rem   check: the unit and stress tests the same way, without the editor.
rem   BLENDITY_VCVARS_VER=14.51: build with that MSVC toolset when Visual Studio has it (round 579: CI pins it - a new
rem   runner image's default compiler, 14.52, built programs that crashed); without it, the default toolset.
rem   BLENDITY_VCVARS_STRICT=1: when that toolset is not installed, stop instead of building with the default one.
rem   BLENDITY_PDB=1: a release build with its symbols beside each program (.pdb), so a crash report names its frames.
rem   BLENDITY_NO_LTCG=1: no whole-program optimization (/GL, /LTCG) - a faster build for quick local runs, not for checks:
rem   with /fp:fast, MSVC then compiles two code paths differently that some tests compare bit for bit.
rem   BLENDITY_INCREMENTAL=1: local release app, tests, or app-tests, in a separate scratch package.
rem   installer: the app, then dist\installers\Blendity-Setup-<VERSION>.exe with Inno Setup 6 (task 0076).
setlocal enabledelayedexpansion

set CONFIG=%1
if "%CONFIG%"=="" set CONFIG=release
set TARGET=%2
if "%TARGET%"=="" set TARGET=all
if "%BLENDITY_INCREMENTAL%"=="1" if not defined _BLENDITY_INCREMENTAL_PLAN (
  py -3 "%~dp0tools\dev\incremental_windows.py" "%CONFIG%" "%TARGET%"
  exit /b !errorlevel!
)

where cl >nul 2>nul
if errorlevel 1 (
  set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
  set "VSDIR="
  if exist "!VSWHERE!" (
    for /f "usebackq tokens=*" %%i in (`"!VSWHERE!" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
  )
  if "!VSDIR!"=="" (
    for /d %%v in ("%ProgramFiles%\Microsoft Visual Studio\*" "%ProgramFiles(x86)%\Microsoft Visual Studio\*") do (
      for /d %%e in ("%%v\*") do if exist "%%e\VC\Auxiliary\Build\vcvars64.bat" set "VSDIR=%%e"
    )
  )
  if "!VSDIR!"=="" (
    echo [blendity] Could not find Visual Studio C++ tools. Install "Desktop development with C++".
    exit /b 1
  )
  rem Round 579 (task 0561): BLENDITY_VCVARS_VER names a toolset (14.51, or a whole version); the newest installed one
  rem that starts with it is asked of vcvars by its whole version. Not installed: said loudly, and the default toolset
  rem builds - or, with BLENDITY_VCVARS_STRICT=1 (CI, the release), nothing is built: a program from a compiler nobody
  rem saw pass is worse than a red job that is run again.
  set "VCVER_FOUND="
  set "VCVER_ARG="
  if not "%BLENDITY_VCVARS_VER%"=="" (
    for /d %%t in ("!VSDIR!\VC\Tools\MSVC\%BLENDITY_VCVARS_VER%*") do set "VCVER_FOUND=%%~nxt"
    if "!VCVER_FOUND!"=="" (
      echo [blendity] WARNING: BLENDITY_VCVARS_VER=%BLENDITY_VCVARS_VER% is not installed under "!VSDIR!\VC\Tools\MSVC". Installed:
      dir /b "!VSDIR!\VC\Tools\MSVC"
      if "%BLENDITY_VCVARS_STRICT%"=="1" (
        echo [blendity] ERROR: BLENDITY_VCVARS_STRICT=1 - not building with another compiler. On CI: run this job again, it may land on a runner that has the toolset.
        exit /b 1
      )
      echo [blendity] WARNING: building with the DEFAULT toolset.
    ) else (
      set "VCVER_ARG=-vcvars_ver=!VCVER_FOUND!"
    )
  )
  call "!VSDIR!\VC\Auxiliary\Build\vcvars64.bat" !VCVER_ARG! >nul
  if not "!VCVER_FOUND!"=="" if not "!VCToolsVersion!"=="!VCVER_FOUND!" echo [blendity] WARNING: asked for toolset !VCVER_FOUND! but the environment has !VCToolsVersion!
) else (
  if defined _BLENDITY_INCREMENTAL_PLAN (
    echo [blendity] Checking active tools against requested MSVC %BLENDITY_VCVARS_VER%.
  ) else if not "%BLENDITY_VCVARS_VER%"=="" (
    echo [blendity] BLENDITY_VCVARS_VER=%BLENDITY_VCVARS_VER% is ignored: a compiler is already on the PATH - this prompt's toolset builds.
  )
)
rem Every log states its compiler (round 579: one runner image's newer compiler was found only by comparing logs).
for /f "delims=" %%b in ('cl 2^>^&1 ^| findstr /i /c:"version"') do echo [blendity] Compiler: %%b
echo [blendity] Toolset: %VCToolsVersion%

cd /d "%~dp0"
if defined _BLENDITY_INCREMENTAL_PLAN goto resolve_libraries
if not exist build\obj_%CONFIG% mkdir build\obj_%CONFIG%
if not exist dist\windows mkdir dist\windows
rem License texts and notices travel with the binaries (licenses\README.md).
xcopy /e /i /y /q licenses dist\windows\licenses >nul

:resolve_libraries
rem --- Blender's prebuilt libraries (optional) ---------------------------------
rem Blendity uses them when blender\lib\windows_x64 exists (Blender's own layout,
rem fetched from projects.blender.org/blender/lib-windows_x64). Without them it
rem builds the dependency-free versions. BLENDITY_NO_LIBS=1 forces that build;
rem BLENDITY_LIBDIR points elsewhere.
if "%BLENDITY_LIBDIR%"=="" set "BLENDITY_LIBDIR=%~dp0..\blender\lib\windows_x64"
set USE_LIBS=0
set USE_TRACY=0
set LIBDEFS=
set LIBINC=
set LIBLINK=
set LIBDIRS=
if "%BLENDITY_NO_LIBS%"=="1" goto libs_done
if not exist "%BLENDITY_LIBDIR%\tbb\include" goto libs_done
set USE_LIBS=1
set "L=%BLENDITY_LIBDIR%"
call :lib tbb              BL_WITH_TBB         "tbb\include"                                   "tbb\lib\tbb12.lib"
rem Round 419 (ADR 0112): the allocator - BLENDITY_ALLOCATOR=tbbmalloc (the default here: oneTBB's scalable allocator
rem replaces malloc / new process-wide, as Blender's own Windows build does; tbbmalloc_proxy, which needs this build's /MD;
rem TBB_MALLOC_DISABLE_REPLACEMENT=1 turns it off for a run) or system. BLENDITY_NO_TBBMALLOC=1 = system.
set "XTRA=%BLENDITY_LIBDIR%\..\..\extra"
if "%BLENDITY_ALLOCATOR%"=="" set BLENDITY_ALLOCATOR=tbbmalloc
if /i "%BLENDITY_ALLOCATOR%"=="auto" set BLENDITY_ALLOCATOR=tbbmalloc
if "%BLENDITY_NO_TBBMALLOC%"=="1" if /i "%BLENDITY_ALLOCATOR%"=="tbbmalloc" set BLENDITY_ALLOCATOR=system
if /i not "%BLENDITY_ALLOCATOR%"=="tbbmalloc" if /i not "%BLENDITY_ALLOCATOR%"=="system" (
  echo [blendity] BLENDITY_ALLOCATOR=%BLENDITY_ALLOCATOR%: not an allocator ^(tbbmalloc, system^)
  exit /b 1
)
if /i "%BLENDITY_ALLOCATOR%"=="tbbmalloc" if exist "%BLENDITY_LIBDIR%\tbb\lib\tbbmalloc_proxy.lib" set LIBDEFS=%LIBDEFS% /DBL_WITH_TBBMALLOC
if /i "%BLENDITY_ALLOCATOR%"=="tbbmalloc" if exist "%BLENDITY_LIBDIR%\tbb\lib\tbbmalloc_proxy.lib" set LIBLINK=!LIBLINK! "%L%\tbb\lib\tbbmalloc_proxy.lib" /INCLUDE:__TBB_malloc_proxy
rem Tracy (a developer's profiler, BLENDITY_TRACY=1 only; never in a release): its client from ..\blender\extra\tracy
rem (packaging\fetch_blender_libs.sh --extras), collecting only while a viewer is connected (TRACY_ON_DEMAND).
if "%BLENDITY_TRACY%"=="1" if exist "%XTRA%\tracy\public\TracyClient.cpp" set USE_TRACY=1
if "%BLENDITY_TRACY%"=="1" if not "%USE_TRACY%"=="1" echo [blendity] BLENDITY_TRACY=1 but %XTRA%\tracy isn't there ^(packaging\fetch_blender_libs.sh --extras^): built without it
if "%USE_TRACY%"=="1" set LIBDEFS=%LIBDEFS% /DBL_WITH_TRACY /DTRACY_ENABLE /DTRACY_ON_DEMAND
if "%USE_TRACY%"=="1" set LIBINC=%LIBINC% /I"%XTRA%\tracy\public"
if "%USE_TRACY%"=="1" set LIBLINK=!LIBLINK! dbghelp.lib

call :lib embree           BL_WITH_EMBREE      "embree\include"                                "embree\lib\embree4.lib"
call :lib openimagedenoise BL_WITH_OIDN        "openimagedenoise\include"                      "openimagedenoise\lib\OpenImageDenoise.lib"
call :lib eigen            BL_WITH_EIGEN       "eigen\include\eigen3"                          ""
rem QuadriFlow (task 0241, ADR 0077): Blender's bundled copy in extern\quadriflow, with Eigen.
if exist "%L%\eigen\include\eigen3" set USE_QUADRIFLOW=1
rem (WIN32: LEMON's Windows paths key on Blender's define; __TBB_NO_IMPLICIT_LINKAGE: with WIN32 on, a TBB header reached through the libraries' includes auto-linked tbb12.lib by its bare name)
if "%USE_QUADRIFLOW%"=="1" set LIBDEFS=%LIBDEFS% /DBL_WITH_QUADRIFLOW /D_USE_MATH_DEFINES /DWIN32 /D__TBB_NO_IMPLICIT_LINKAGE
if "%USE_QUADRIFLOW%"=="1" set LIBINC=%LIBINC% /Iextern\quadriflow\src /Iextern\quadriflow\3rd\pcg32 /Iextern\quadriflow\3rd\lemon-1.3.1 /Iextern\quadriflow\lemon_gen
call :lib opensubdiv       BL_WITH_OPENSUBDIV  "opensubdiv\include"                            "opensubdiv\lib\osdCPU.lib"
call :lib openexr          BL_WITH_OPENEXR     "openexr\include openexr\include\OpenEXR imath\include imath\include\Imath" "openexr\lib\OpenEXR.lib openexr\lib\OpenEXRCore.lib openexr\lib\Iex.lib openexr\lib\IlmThread.lib imath\lib\Imath.lib"
call :lib opencolorio      BL_WITH_OCIO        "opencolorio\include"                           "opencolorio\lib\OpenColorIO.lib"
call :lib manifold         BL_WITH_MANIFOLD    "manifold\include"                              "manifold\lib\manifold.lib"
call :lib meshoptimizer    BL_WITH_MESHOPT     "meshoptimizer\include"                         "meshoptimizer\lib\meshoptimizer.lib"
call :lib openpgl          BL_WITH_OPENPGL     "openpgl\include"                               "openpgl\lib\openpgl.lib"
call :lib jolt             BL_WITH_JOLT        "jolt\include"                                  "jolt\lib\Jolt.lib"
call :lib jpeg             BL_WITH_LIBJPEG     "jpeg\include"                                  "jpeg\lib\libjpeg.lib"
call :lib png              BL_WITH_LIBPNG      "png\include zlib\include"                      "png\lib\libpng.lib zlib\lib\libz_st.lib"
call :lib zstd             BL_WITH_ZSTD        "zstd\include"                                  "zstd\lib\zstd_static.lib"
rem Video files (task 0077): Blender's FFmpeg, whose DLLs sit in its lib folder (copied in :deploy_dlls).
call :lib ffmpeg           BL_WITH_FFMPEG      "ffmpeg\include"                                "ffmpeg\lib\avformat.lib ffmpeg\lib\avcodec.lib ffmpeg\lib\swscale.lib ffmpeg\lib\avutil.lib"
rem GPU rendering needs both public headers and the shaderc import library. The Vulkan loader comes with the driver.
set "SHADERC_LIB=shaderc\lib\shaderc_shared.lib"
if exist "%L%\vulkan\include\vulkan\vulkan.h" if exist "%L%\shaderc\include\shaderc\shaderc.h" if exist "%L%\%SHADERC_LIB%" (
  call :lib shaderc BL_WITH_VULKAN "shaderc\include vulkan\include" "%SHADERC_LIB%"
)
rem VR (round 383): the OpenXR SDK's headers; its loader DLL (bin\) is loaded at run time and copied beside Blendity.
call :lib openxr           BL_WITH_OPENXR      "openxr\include"                                ""
rem ABI settings the libraries were built with (blender\build_files\build_environment\cmake).
set LIBDEFS=%LIBDEFS% /DIMATH_DLL /DOPENEXR_DLL /DMANIFOLD_PAR=1 /DJPH_SHARED_LIBRARY /DJPH_FLOATING_POINT_EXCEPTIONS_ENABLED /DJPH_DOUBLE_PRECISION /DJPH_CROSS_PLATFORM_DETERMINISTIC /DJPH_USE_CPU_COMPUTE /DJPH_OBJECT_STREAM /DJPH_USE_SSE4_1 /DJPH_USE_SSE4_2
:libs_done
set "USE_RTC=0"
if not "%BLENDITY_NO_LIBS%"=="1" if defined BLENDITY_RTC_ROOT (
  for %%f in (include\rtc\rtc.h lib\datachannel.lib bin\datachannel.dll LICENSE share\licenses\OpenSSL.txt share\licenses\plog.txt) do if not exist "%BLENDITY_RTC_ROOT%\%%f" (
    echo [blendity] Incomplete libdatachannel SDK: missing %%f
    exit /b 1
  )
  set "USE_RTC=1"
  set LIBDEFS=!LIBDEFS! /DBL_WITH_DATACHANNEL
  set LIBINC=!LIBINC! /I"%BLENDITY_RTC_ROOT%\include"
  set LIBLINK=!LIBLINK! "%BLENDITY_RTC_ROOT%\lib\datachannel.lib"
  echo [blendity] Collaboration enabled with libdatachannel in "%BLENDITY_RTC_ROOT%"
)

rem --- NVIDIA OptiX (task 0169, ADR 0054; ADR 0037 before it) --------------------------------------------
rem The kernel's PTX is committed (src\render\optix\optix_kernel_ptx.h, written by tools\optix_ptx_embed.bat), so a
rem build needs only OptiX's host headers: OPTIX_ROOT_DIR, the newest "OptiX SDK *" NVIDIA installs under ProgramData,
rem or - only when BLENDITY_FETCH_OPTIX=1 (CI) - NVIDIA's public optix-dev headers at a pinned tag, fetched into
rem build\optix\sdk (the builder takes them from NVIDIA under NVIDIA's terms; nothing NVIDIA's is committed). At run
rem time only NVIDIA's driver is needed. BLENDITY_NO_OPTIX=1 leaves it out. Without the committed header, a machine
rem with the CUDA Toolkit compiles the kernel itself as before (tools\ptx_compile.cpp through NVRTC).
set USE_OPTIX=0
set OPTIX_DEV_TAG=v9.1.0
rem (the same tag as build.sh's OPTIX_DEV_TAG and the committed PTX's OptiX version: change them together)
if "%BLENDITY_NO_OPTIX%"=="1" goto optix_done
rem Without OPTIX_ROOT_DIR, the most recently installed SDK under NVIDIA's default folder.
if "%OPTIX_ROOT_DIR%"=="" for /f "delims=" %%o in ('dir /b /ad /o-d "%ProgramData%\NVIDIA Corporation\OptiX SDK *" 2^>nul') do if not defined OPTIX_ROOT_DIR set "OPTIX_ROOT_DIR=%ProgramData%\NVIDIA Corporation\%%o"
if "%OPTIX_ROOT_DIR%"=="" if "%BLENDITY_FETCH_OPTIX%"=="1" if not exist build\optix\sdk\include\optix.h git clone --quiet --depth 1 --branch %OPTIX_DEV_TAG% https://github.com/NVIDIA/optix-dev.git build\optix\sdk || echo [blendity] Fetching NVIDIA's OptiX headers %OPTIX_DEV_TAG% failed
if "%OPTIX_ROOT_DIR%"=="" if exist build\optix\sdk\include\optix.h set "OPTIX_ROOT_DIR=%CD%\build\optix\sdk"
if not exist "%OPTIX_ROOT_DIR%\include\optix.h" goto optix_done
if not exist src\render\optix\optix_kernel_ptx.h (
  echo [blendity] No committed OptiX kernel ^(src\render\optix\optix_kernel_ptx.h: tools\optix_ptx_embed.bat writes it^): building without OptiX
  goto optix_done
)
:optix_on
set USE_OPTIX=1
set LIBDEFS=%LIBDEFS% /DBL_WITH_OPTIX
rem (optixInit finds the driver's OptiX through the registry and the device manager)
set LIBLINK=%LIBLINK% advapi32.lib cfgmgr32.lib
set LIBINC=%LIBINC% /I"%OPTIX_ROOT_DIR%\include" /Isrc\render\optix /Iextern\cuew\include
echo [blendity] With NVIDIA OptiX: its headers from %OPTIX_ROOT_DIR%, the kernel from src\render\optix
:optix_done
rem A build that asked for the fetch (CI, the release) must have OptiX: else it would ship without it, quietly.
if "%BLENDITY_FETCH_OPTIX%"=="1" if not "%USE_OPTIX%"=="1" if not "%BLENDITY_NO_OPTIX%"=="1" (
  echo [blendity] BLENDITY_FETCH_OPTIX=1 but OptiX isn't built in ^(no headers^): stopping
  exit /b 1
)

rem The build's identity (task 0079): VERSION's number, and CI's release tag (BLENDITY_BUILD) or "dev".
set /p BL_VERSION_NUMBER=<VERSION
if "%BLENDITY_BUILD%"=="" set BLENDITY_BUILD=dev
set LIBDEFS=%LIBDEFS% /DBL_VERSION_NUMBER=%BL_VERSION_NUMBER% /DBL_BUILD=%BLENDITY_BUILD%
rem /bigobj (round 512): the largest test files are near the 65,536-section limit of an object file.
set COMMON=/nologo /Iextern\sky\include /Iextern\monocypher /std:c++17 /EHsc /W3 /MP /utf-8 /bigobj /D_CRT_SECURE_NO_WARNINGS /DNOMINMAX /permissive- /Zc:__cplusplus %LIBDEFS% %LIBINC%
rem Blender's libraries use the DLL runtime (/MD); the dependency-free build
rem stays a single static executable (/MT).
set CRT=/MT
if "%USE_LIBS%"=="1" set CRT=/MD
if /i "%CONFIG%"=="debug" (
  if "%USE_LIBS%"=="1" (set FLAGS=%COMMON% /Od /Zi /MD /DBL_DEBUG) else (set FLAGS=%COMMON% /Od /Zi /MTd /DBL_DEBUG)
) else (
  set FLAGS=%COMMON% /O2 /Oi /GL /fp:fast %CRT% /DNDEBUG
)
if "%USE_LIBS%"=="1" (echo [blendity] Using Blender libraries from %BLENDITY_LIBDIR%:%LIBDIRS% - the allocator: %BLENDITY_ALLOCATOR%) else if "%BLENDITY_NO_LIBS%"=="1" (echo [blendity] Dependency-free build ^(BLENDITY_NO_LIBS^)) else (echo [blendity] Dependency-free build ^(no blender\lib\windows_x64: bash packaging\fetch_blender_libs.sh windows_x64 fetches them^))
set OBJ=build\obj_%CONFIG%
if defined _BLENDITY_INCREMENTAL_PLAN set "OBJ=%_BLENDITY_INCREMENTAL_PLAN%"
rem The sources in a response file: listed on the command line they passed cmd's 8191-character limit.
rem cl /Fo and the incremental builder both key objects by basename. Give
rem nested sources distinct translation units even for jobs.cpp, test_editor.cpp etc.
set "AC_DIR=build\ac123_%CONFIG%"
if not exist "%AC_DIR%" mkdir "%AC_DIR%" || exit /b 1
set "FLAGS=%FLAGS% /I%AC_DIR%"
type nul > "%AC_DIR%\vg124_groups.inc" || exit /b 1
type nul > "%AC_DIR%\ll125_groups.inc" || exit /b 1
type nul > "%AC_DIR%\a126_groups.inc" || exit /b 1
set "TEST_SRC=@%OBJ%\tests.rsp"
> "%OBJ%\tests.rsp" (
  for %%f in (tests\*.cpp) do echo %%f
  call :artist_sources tests tests || exit /b 1
  for /f %%f in ('dir /b /on tests\vg124\test_????.cpp 2^>nul ^| findstr /r /x "test_[0-9][0-9][0-9][0-9]\.cpp"') do (
    set "stem=%%~nf"
    >> "%AC_DIR%\vg124_groups.inc" echo VG124_TEST^(!stem:~5!^)|| exit /b 1
    > "%AC_DIR%\vg124_%%f" echo #include "../../tests/vg124/%%f"|| exit /b 1
    echo %AC_DIR%\vg124_%%f
  )
  for /f %%f in ('dir /b /on tests\ll125\test_????.cpp 2^>nul ^| findstr /r /x "test_[0-9][0-9][0-9][0-9]\.cpp"') do (
    set "stem=%%~nf"
    >> "%AC_DIR%\ll125_groups.inc" echo LL125_TEST^(!stem:~5!^)|| exit /b 1
    > "%AC_DIR%\ll125_%%f" echo #include "../../tests/ll125/%%f"|| exit /b 1
    echo %AC_DIR%\ll125_%%f
  )
  for %%d in (journeys baked accessibility) do (
    for %%f in (tests\vg124\%%d\*.cpp) do (
      > "%AC_DIR%\vg124_%%d_%%~nxf" echo #include "../../%%f"|| exit /b 1
      echo %AC_DIR%\vg124_%%d_%%~nxf
    )
  )
  for %%f in (tests\ac123\test_*.cpp) do (
    > "%AC_DIR%\ac123_%%~nxf" echo #include "../../%%f"|| exit /b 1
    echo %AC_DIR%\ac123_%%~nxf
  )
)
set "STRESS_SRC=stress\stress_main.cpp"
if exist stress\ac123\stress_ac123.cpp set "STRESS_SRC=%STRESS_SRC% stress\ac123\stress_ac123.cpp"
for %%f in (stress\vg124\*.cpp) do (
  > "%AC_DIR%\vg124_stress_%%~nxf" echo #include "../../%%f"|| exit /b 1
  set "STRESS_SRC=!STRESS_SRC! %AC_DIR%\vg124_stress_%%~nxf"
)
> "%OBJ%\stress.rsp" (
  for %%f in (%STRESS_SRC%) do echo %%f
  call :artist_sources stress stress || exit /b 1
)
set "STRESS_SRC=@%OBJ%\stress.rsp"
set SRCRSP=%OBJ%\sources.rsp
> "%SRCRSP%" (
  for %%d in (core image render scene texture editor research platform deps) do (
    for %%f in (src\%%d\*.cpp) do echo %%f
  )
  for %%d in (scene editor render) do (
    for %%f in (src\%%d\vg124\*.cpp) do (
      > "%AC_DIR%\vg124_%%d_%%~nxf" echo #include "../../%%f"|| exit /b 1
      echo %AC_DIR%\vg124_%%d_%%~nxf
    )
  )
  for %%d in (scene editor) do (
    for %%f in (src\%%d\ac123\*.cpp) do (
      > "%AC_DIR%\ac123_%%d_%%~nxf" echo #include "../../%%f"|| exit /b 1
      echo %AC_DIR%\ac123_%%d_%%~nxf
    )
    for %%f in (src\%%d\ll125\ll125_*.cpp) do (
      > "%AC_DIR%\ll125_%%d_%%~nxf" echo #include "../../%%f"|| exit /b 1
      echo %AC_DIR%\ll125_%%d_%%~nxf
    )
  )
  for %%d in (editor image texture) do call :artist_sources src\%%d %%d || exit /b 1
  rem Blender's own bundled dependencies (see extern\README.md)
  echo extern\ufbx\ufbx.c
  echo extern\monocypher\monocypher.c
  echo extern\monocypher\optional\monocypher-ed25519.c
  echo extern\sky\source\sky_hosek.cpp
  echo extern\sky\source\sky_multiple_scattering.cpp
  if "%USE_OPTIX%"=="1" echo extern\cuew\src\cuew.c
  if "%USE_TRACY%"=="1" echo "%XTRA%\tracy\public\TracyClient.cpp"
  if "%USE_QUADRIFLOW%"=="1" for %%f in (adjacent-matrix dedge hierarchy loader localsat merge-vertex optimizer parametrizer parametrizer-flip parametrizer-int parametrizer-mesh parametrizer-scale parametrizer-sing subdivide) do echo extern\quadriflow\src\%%f.cpp
  if "%USE_QUADRIFLOW%"=="1" for %%f in (arg_parser base color lp_base lp_skeleton random) do echo extern\quadriflow\3rd\lemon-1.3.1\lemon\%%f.cc
  if "%USE_QUADRIFLOW%"=="1" echo extern\quadriflow\3rd\lemon-1.3.1\lemon\bits\windows.cc
)
set LIBSRC=@%SRCRSP%
set "APP_SRC=src\app\main.cpp"
set "APP_LINK=/SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup"
set "CONSOLE_LINK=/SUBSYSTEM:CONSOLE"
set LINKFLAGS=/link /LTCG /INCREMENTAL:NO user32.lib gdi32.lib shell32.lib comdlg32.lib ole32.lib winhttp.lib ws2_32.lib %LIBLINK%
if "%BLENDITY_NO_LTCG%"=="1" set FLAGS=!FLAGS:/GL=!
if "%BLENDITY_NO_LTCG%"=="1" set LINKFLAGS=!LINKFLAGS:/LTCG=!
rem Round 579: BLENDITY_PDB=1 keeps a release build's symbols (/Z7 in the objects, a .pdb beside each program). The code
rem is the same (/OPT:REF and /OPT:ICF stay as a release link has them); the stress program's crash report then names
rem its frames instead of printing ? for them.
if "%BLENDITY_PDB%"=="1" if /i not "%CONFIG%"=="debug" set FLAGS=!FLAGS! /Z7
if "%BLENDITY_PDB%"=="1" if /i not "%CONFIG%"=="debug" set LINKFLAGS=!LINKFLAGS! /DEBUG /OPT:REF /OPT:ICF
if /i "%CONFIG%"=="debug" set LINKFLAGS=/link /DEBUG user32.lib gdi32.lib shell32.lib comdlg32.lib ole32.lib winhttp.lib ws2_32.lib %LIBLINK%
if defined _BLENDITY_INCREMENTAL_PLAN goto incremental_plan
if "%USE_LIBS%"=="1" call :deploy_dlls
  if "%USE_RTC%"=="1" (call :deploy_rtc || exit /b 1)

if /i "%TARGET%"=="all" goto all
if /i "%TARGET%"=="app" goto app
if /i "%TARGET%"=="installer" goto app
if /i "%TARGET%"=="stress" goto stress
if /i "%TARGET%"=="tests" goto tests
if /i "%TARGET%"=="check" goto check

goto app

:incremental_plan
rem Record the existing source, linker and deployment choices for the local build worker.
> "%OBJ%\app.rsp" (
  echo %APP_SRC%
)
> "%OBJ%\deploy.txt" (
  if "%USE_LIBS%"=="1" call :deploy_dlls
  if "%USE_RTC%"=="1" (call :deploy_rtc || exit /b 1)
)
py -3 "%~dp0tools\dev\incremental_windows.py" --resolve
exit /b %errorlevel%

:app
echo [blendity] Building editor (%CONFIG%)...
rem BLENDITY_OUT lets you build while a copy of the editor is still running.
if "%BLENDITY_OUT%"=="" set BLENDITY_OUT=dist\windows\Blendity.exe
cl %FLAGS% /Fo%OBJ%\ /Fe:%BLENDITY_OUT% %LIBSRC% %APP_SRC% %LINKFLAGS% %APP_LINK%
if errorlevel 1 exit /b 1
call :warm_shaders
if /i "%TARGET%"=="installer" goto installer
goto done

:stress
echo [blendity] Building stress tests (%CONFIG%)...
cl %FLAGS% /Fo%OBJ%\ /Fe:dist\windows\blendity_stress.exe %LIBSRC% %STRESS_SRC% %LINKFLAGS% %CONSOLE_LINK%
if errorlevel 1 exit /b 1
goto done

:tests
echo [blendity] Building unit tests (%CONFIG%)...
cl %FLAGS% /Fo%OBJ%\ /Fe:dist\windows\blendity_tests.exe %LIBSRC% %TEST_SRC% %LINKFLAGS% %CONSOLE_LINK%
if errorlevel 1 exit /b 1
goto done

:check
echo [blendity] Building unit and stress tests (%CONFIG%, one compile)...
cl /c %FLAGS% /Fo%OBJ%\ %LIBSRC% %STRESS_SRC% %TEST_SRC%
if errorlevel 1 exit /b 1
call :object_lists
cl %FLAGS% /Fe:dist\windows\blendity_tests.exe @%TESTRSP% %LINKFLAGS% %CONSOLE_LINK%
if errorlevel 1 exit /b 1
cl %FLAGS% /Fe:dist\windows\blendity_stress.exe @%STRESSRSP% %LINKFLAGS% %CONSOLE_LINK%
if errorlevel 1 exit /b 1
goto done

:all
rem Round 492 (ADR 0133): one compile for the three programs. Each was a full cl of every source before - the same
rem sources three times, a third of the build each; now they differ only in their link (with /GL: their code generation).
rem A source that does not compile stops the build before any program is written, the editor included.
echo [blendity] Building editor, stress tests and unit tests (%CONFIG%, one compile)...
if "%BLENDITY_OUT%"=="" set BLENDITY_OUT=dist\windows\Blendity.exe
cl /c %FLAGS% /Fo%OBJ%\ %LIBSRC% %APP_SRC% %STRESS_SRC% %TEST_SRC%
if errorlevel 1 exit /b 1
call :object_lists
echo [blendity] Linking editor...
cl %FLAGS% /Fe:%BLENDITY_OUT% @%APPRSP% %LINKFLAGS% %APP_LINK%
if errorlevel 1 exit /b 1
call :warm_shaders
echo [blendity] Linking stress tests...
cl %FLAGS% /Fe:dist\windows\blendity_stress.exe @%STRESSRSP% %LINKFLAGS% %CONSOLE_LINK%
if errorlevel 1 exit /b 1
echo [blendity] Linking unit tests...
cl %FLAGS% /Fe:dist\windows\blendity_tests.exe @%TESTRSP% %LINKFLAGS% %CONSOLE_LINK%
if errorlevel 1 exit /b 1
goto done

:installer
rem Inno Setup 6's compiler, then the setup .exe with the app, its DLLs, data, manual and licences.
set "ISCC=%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe"
if not exist "%ISCC%" set "ISCC=%ProgramFiles%\Inno Setup 6\ISCC.exe"
if not exist "%ISCC%" (
  echo [blendity] No Inno Setup 6 ^(jrsoftware.org/isinfo.php^): dist\windows holds the app, unpackaged.
  exit /b 1
)
set /p VERSION=<VERSION
python packaging\make_icon.py build\icons >nul || py packaging\make_icon.py build\icons >nul
"%ISCC%" /Q /DAppVersion=%VERSION% /DIcons=..\..\build\icons packaging\windows\blendity.iss
if errorlevel 1 exit /b 1
echo [blendity] Installer: dist\installers\Blendity-Setup-%VERSION%.exe
goto done

:done
echo [blendity] Done. Binaries are in dist\windows\
endlocal
exit /b 0

:artist_root
for /f %%f in ('dir /b /a-d /on %1\artist126\a126_*.cpp 2^>nul') do (
  > "%AC_DIR%\%2_root_%%f" echo #include "../../%1/artist126/%%f"|| exit /b 1
  echo %AC_DIR%\%2_root_%%f
)
exit /b 0

:artist_sources
rem One group per test owner, even when several translation units implement it.
if "%2"=="image" call :artist_root %1 %2 || exit /b 1
if "%2"=="texture" call :artist_root %1 %2 || exit /b 1
for /f %%d in ('dir /b /ad /on %1\artist126\* 2^>nul') do (
  set "registered="
  for /f %%f in ('dir /b /a-d /on %1\artist126\%%d\a126_*.cpp 2^>nul') do (
    if "%2"=="tests" if not defined registered (
      >> "%AC_DIR%\a126_groups.inc" echo A126_TEST^(%%d^)|| exit /b 1
      set "registered=1"
    )
    > "%AC_DIR%\%2_%%d_%%f" echo #include "../../%1/artist126/%%d/%%f"|| exit /b 1
    echo %AC_DIR%\%2_%%d_%%f
  )
)
exit /b 0

rem call :object_lists - each program's objects in a response file, as the sources are (the command line has an
rem 8191-character limit): what `all` and `check` link after their one compile. An object is named for its source's
rem file name alone (cl's /Fo<folder>), so no two sources may share one.
:object_lists
set APPRSP=%OBJ%\app_objects.rsp
set TESTRSP=%OBJ%\tests_objects.rsp
set STRESSRSP=%OBJ%\stress_objects.rsp
> "%APPRSP%" (
  for /f "usebackq delims=" %%f in ("%SRCRSP%") do echo %OBJ%\%%~nf.obj
  for %%f in ("%APP_SRC%") do echo %OBJ%\%%~nf.obj
)
> "%TESTRSP%" (
  for /f "usebackq delims=" %%f in ("%SRCRSP%") do echo %OBJ%\%%~nf.obj
  for /f "usebackq delims=" %%f in ("%OBJ%\tests.rsp") do echo %OBJ%\%%~nf.obj
)
> "%STRESSRSP%" (
  for /f "usebackq delims=" %%f in ("%SRCRSP%") do echo %OBJ%\%%~nf.obj
  for /f "usebackq delims=" %%f in ("%OBJ%\stress.rsp") do echo %OBJ%\%%~nf.obj
)
exit /b 0

rem call :warm_shaders - task 0211: the GPU shaders compiled now into "shaders" beside the editor, so a new build's
rem first GPU view doesn't wait for them. Only the build with Blender's libraries has a GPU path (and the
rem dependency-free one, built beside it, must not remove its shaders); BLENDITY_NO_WARM=1 skips it; without a card the
rem first GPU view compiles them.
:warm_shaders
if not "%BLENDITY_NO_LIBS%"=="" exit /b 0
if not "%BLENDITY_NO_WARM%"=="" exit /b 0
for %%d in ("%BLENDITY_OUT%") do set "SHADERS=%%~dpdshaders"
if exist "%SHADERS%" rmdir /s /q "%SHADERS%"
start "" /wait "%BLENDITY_OUT%" --warm-shaders "%SHADERS%"
if errorlevel 1 goto app_not_warmed
echo [blendity] GPU shaders compiled into "%SHADERS%"
exit /b 0
:app_not_warmed
echo [blendity] No GPU shaders compiled ahead: no card opened. The first GPU view compiles them.
exit /b 0

rem call :lib <folder> <define> "<include dirs>" "<link libs>"  (paths relative to the lib dir)
:lib
if not exist "%L%\%~1" exit /b 0
set LIBDEFS=!LIBDEFS! /D%~2
for %%i in (%~3) do set LIBINC=!LIBINC! /I"%L%\%%i"
for %%i in (%~4) do set LIBLINK=!LIBLINK! "%L%\%%i"
set LIBDIRS=!LIBDIRS! %~1
exit /b 0

rem Copy the release DLLs (no debug, SYCL-device or Python files) and the MSVC
rem runtime next to the executables, so dist\windows runs on any PC. OpenImageDenoise's
rem CUDA and HIP modules go too (task 0094), but never a Git LFS pointer left by a
rem clone that didn't fetch them (a few hundred bytes): every DLL must be over 4 KB.
:deploy_dlls
rem openjph (OpenEXR), dpcpp's SYCL runtime (Embree) and aom (FFmpeg's AV1) are runtime-only dependencies.
for %%d in (%LIBDIRS% imath openjph dpcpp aom) do (
  if exist "%L%\%%d\bin" (
    for %%f in ("%L%\%%d\bin\*.dll") do (
      echo %%~nxf| findstr /i /r "_d\. _d_ [0-9]d\.dll loaderd\.dll zerod\.dll v2d\.dll debug _sycl eigen_" >nul || if %%~zf GTR 4096 call :deploy_file "%%f"
    )
  )
)
rem FFmpeg keeps its DLLs in lib\, beside the import libraries (not ffmpeg.exe: Blendity encodes in-process).
if exist "%L%\ffmpeg\lib" for %%n in (avcodec avformat avutil swscale swresample) do for %%f in ("%L%\ffmpeg\lib\%%n-*.dll") do call :deploy_file "%%f"
rem Blender's colour management config (OpenColorIO views: AgX, Filmic, ...).
set "OCIO_CFG=%~dp0..\blender\release\datafiles\colormanagement"
if exist "%L%\opencolorio" if exist "%OCIO_CFG%\config.ocio" call :deploy_ocio
if defined VCToolsRedistDir (
  for /d %%c in ("%VCToolsRedistDir%x64\Microsoft.VC*.CRT") do for %%f in ("%%c\*.dll") do call :deploy_file "%%f"
)
if defined _BLENDITY_INCREMENTAL_PLAN exit /b 0
rem Round 512: Embree's DLL needs dpcpp's SYCL runtime (sycl*.dll - sycl9.dll today -, ur_loader.dll, ur_win_proxy_loader.dll, xptifw.dll);
rem without it every executable here exits at once, with no message. A library tree with no dpcpp folder is said so.
if exist dist\windows\embree4.dll if not exist dist\windows\sycl*.dll (
  echo [blendity] WARNING: embree4.dll needs dpcpp's SYCL runtime ^(sycl*.dll and the ur_ / xptifw DLLs^) and dist\windows has none.
  if not exist "%L%\dpcpp\bin\sycl*.dll" echo [blendity]          "%L%\dpcpp\bin" has none either: fetch Blender's dpcpp library.
  echo [blendity]          Without them the programs here exit at once, without a word.
)
exit /b 0

:deploy_rtc
rem The upstream SDK uses the shared MSVC runtime even without the Blender libraries.
if "%USE_LIBS%"=="0" if defined VCToolsRedistDir (
  for /d %%c in ("%VCToolsRedistDir%x64\Microsoft.VC*.CRT") do for %%f in ("%%c\*.dll") do call :deploy_file "%%f"
)
if defined _BLENDITY_INCREMENTAL_PLAN (
  echo dll^|"%BLENDITY_RTC_ROOT%\bin\datachannel.dll"
) else (
  copy /y "%BLENDITY_RTC_ROOT%\bin\datachannel.dll" dist\windows\ >nul || exit /b 1
)
if defined _BLENDITY_INCREMENTAL_PLAN (
  echo rtc-notices^|"%BLENDITY_RTC_ROOT%"
) else (
  if not exist dist\windows\licenses\libdatachannel mkdir dist\windows\licenses\libdatachannel
  copy /y "%BLENDITY_RTC_ROOT%\LICENSE" dist\windows\licenses\libdatachannel\ >nul || exit /b 1
  copy /y "%BLENDITY_RTC_ROOT%\share\licenses\*.txt" dist\windows\licenses\libdatachannel\ >nul || exit /b 1
)
exit /b 0

:deploy_file
if not exist "%~1" exit /b 0
if defined _BLENDITY_INCREMENTAL_PLAN (
  echo dll^|"%~f1"
) else (
  copy /y "%~1" dist\windows\ >nul
)
exit /b 0

:deploy_ocio
if defined _BLENDITY_INCREMENTAL_PLAN (
  echo ocio^|"%OCIO_CFG%"
) else (
  xcopy /e /i /y /q "%OCIO_CFG%" dist\windows\datafiles\colormanagement >nul
)
exit /b 0
