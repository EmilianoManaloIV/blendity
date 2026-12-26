#!/usr/bin/env bash
# Blendity - Linux / macOS build without CMake.
# Needs only a C++17 compiler (g++ 9+ or clang 10+) and, on Linux, the X11 headers
# (Debian/Ubuntu: sudo apt install g++ libx11-dev).
# Usage: [JOBS=positive-count] ./build.sh [release|debug] [app|stress|tests|all]
set -euo pipefail
cd "$(dirname "$0")"

CONFIG="${1:-release}"
TARGET="${2:-all}"
OS="$(uname -s)"
# CI sets CXX="ccache g++" and CC="ccache gcc" (round 492, ADR 0133): a compiler cache kept between runs. Any
# wrapper works the same way; nothing here needs one.
CXX="${CXX:-c++}"
JOBS="${JOBS:-$( (command -v nproc >/dev/null && nproc) || sysctl -n hw.ncpu 2>/dev/null || echo 4)}"
if ! [[ "$JOBS" =~ ^[0-9]+$ && "$JOBS" =~ [1-9] ]]; then
  echo "[blendity] JOBS must be a positive integer (received '$JOBS')." >&2
  exit 2
fi

# The build's identity (task 0079): VERSION's number, and CI's release tag (BLENDITY_BUILD) or "dev".
IDFLAGS="-DBL_VERSION_NUMBER=$(tr -d ' \r\n' < VERSION) -DBL_BUILD=${BLENDITY_BUILD:-dev}"
FLAGS="$IDFLAGS -Iextern/sky/include -Iextern/monocypher -std=c++17 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -pthread"
if [ "$CONFIG" = "debug" ]; then FLAGS="$FLAGS -O0 -g -DBL_DEBUG"; else FLAGS="$FLAGS -O2 -DNDEBUG"; fi
# Extra compiler and linker flags from the environment (CI's sanitizer job: EXTRA_FLAGS="-fsanitize=address,undefined").
FLAGS="$FLAGS ${EXTRA_FLAGS:-}"

if [ "$OS" = "Darwin" ]; then
  PLATFORM_SRC="src/platform/platform_cocoa.mm"
  LIBS="-framework Cocoa -framework QuartzCore -liconv"  # (iconv: Shift-JIS text, task 0136)
  OUT="dist/macos"
else
  PLATFORM_SRC="src/platform/platform_x11.cpp"
  LIBS="-lX11 -ldl -static-libstdc++ -static-libgcc"
  OUT="dist/linux"
fi

# --- Blender's prebuilt libraries (optional) -----------------------------------
# Used when ../blender/lib/<platform> exists (Blender's own layout, from
# projects.blender.org/blender/lib-linux_x64 or lib-macos_arm64). Otherwise the
# dependency-free versions are built. BLENDITY_NO_LIBS=1 forces that build.
# Select by compiler target so a cross compiler does not inherit its host's bundle.
TARGET_TRIPLE="$($CXX ${EXTRA_FLAGS:-} -dumpmachine)"
case "$TARGET_TRIPLE" in
  x86_64-*-linux*|x86_64-linux*) LIBPLAT=linux_x64 ;;
  arm64-apple-darwin*|aarch64-apple-darwin*) LIBPLAT=macos_arm64 ;;
  *) LIBPLAT="" ;;  # No pinned Blender bundle for this target.
esac
if [ "$OS" = "Darwin" ]; then SOEXT=dylib; else SOEXT=so; fi
LIBDIR="${BLENDITY_LIBDIR:-}"
if [ -z "$LIBDIR" ] && [ -n "$LIBPLAT" ]; then LIBDIR="../blender/lib/$LIBPLAT"; fi
USE_LIBS=0
USE_QUADRIFLOW=0
EXTRA_C_SRC=""
CEXTRA=""
LIBFLAGS=""
LIBLINK=""
LIBDIRS=""
addlib() {  # folder define "include dirs" "libraries (lib/ relative files)"
  [ -d "$LIBDIR/$1" ] || return 0
  LIBFLAGS="$LIBFLAGS -D$2"
  for i in $3; do LIBFLAGS="$LIBFLAGS -isystem $LIBDIR/$i"; done
  for l in $4; do LIBLINK="$LIBLINK $LIBDIR/$l"; done
  LIBDIRS="$LIBDIRS $1"
}
if [ -z "${BLENDITY_NO_LIBS:-}" ] && [ -n "$LIBDIR" ] && [ -d "$LIBDIR/tbb/include" ]; then
  USE_LIBS=1
  # zlib: Blender's static one (Linux); macOS's own where Blender's lib folder has none.
  ZLIB_A="zlib/lib/libz.a"
  [ -f "$LIBDIR/$ZLIB_A" ] || ZLIB_A=""
  addlib tbb              BL_WITH_TBB        "tbb/include"                    "tbb/lib/libtbb.$SOEXT"
  addlib embree           BL_WITH_EMBREE     "embree/include"                 "embree/lib/libembree4.$SOEXT"
  addlib openimagedenoise BL_WITH_OIDN       "openimagedenoise/include"       "openimagedenoise/lib/libOpenImageDenoise.$SOEXT"
  addlib eigen            BL_WITH_EIGEN      "eigen/include/eigen3"           ""
  # QuadriFlow (task 0241, ADR 0077): Blender's bundled copy in extern/quadriflow, with Eigen.
  if [ -d "$LIBDIR/eigen/include/eigen3" ]; then
    USE_QUADRIFLOW=1
    LIBFLAGS="$LIBFLAGS -DBL_WITH_QUADRIFLOW -D_USE_MATH_DEFINES -Iextern/quadriflow/src -Iextern/quadriflow/3rd/pcg32 -Iextern/quadriflow/3rd/lemon-1.3.1 -Iextern/quadriflow/lemon_gen"
  fi
  addlib opensubdiv       BL_WITH_OPENSUBDIV "opensubdiv/include"             "opensubdiv/lib/libosdCPU.$SOEXT"
  addlib openexr          BL_WITH_OPENEXR    "openexr/include openexr/include/OpenEXR imath/include imath/include/Imath" \
                                             "openexr/lib/libOpenEXR.$SOEXT openexr/lib/libOpenEXRCore.$SOEXT openexr/lib/libIex.$SOEXT openexr/lib/libIlmThread.$SOEXT imath/lib/libImath.$SOEXT"
  addlib opencolorio      BL_WITH_OCIO       "opencolorio/include"            "opencolorio/lib/libOpenColorIO.$SOEXT"
  addlib manifold         BL_WITH_MANIFOLD   "manifold/include"               "manifold/lib/libmanifold.a"
  addlib meshoptimizer    BL_WITH_MESHOPT    "meshoptimizer/include"          "meshoptimizer/lib/libmeshoptimizer.$SOEXT"
  addlib openpgl          BL_WITH_OPENPGL    "openpgl/include"                "openpgl/lib/libopenpgl.a"
  addlib jolt             BL_WITH_JOLT       "jolt/include"                   "jolt/lib/libJolt.$SOEXT"
  addlib jpeg             BL_WITH_LIBJPEG    "jpeg/include"                   "jpeg/lib/libjpeg.a"
  addlib png              BL_WITH_LIBPNG     "png/include zlib/include"       "png/lib/libpng.a $ZLIB_A"
  addlib zstd             BL_WITH_ZSTD       "zstd/include"                   "zstd/lib/libzstd.a"
  # Video files (task 0077): Blender's FFmpeg, static with its codecs, in Blender's link order
  # (build_files/cmake/platform/platform_unix.cmake, platform_apple.cmake); zlib again after it.
  FFL=""
  for c in avformat avcodec swscale swresample avutil mp3lame opus theoraenc theoradec theora vorbisenc vorbisfile vorbis ogg vpx x264 x265 aom; do
    [ -f "$LIBDIR/ffmpeg/lib/lib$c.a" ] && FFL="$FFL ffmpeg/lib/lib$c.a"
  done
  [ -f "$LIBDIR/openjpeg/lib/libopenjp2.a" ] && FFL="$FFL openjpeg/lib/libopenjp2.a"  # (FFmpeg's JPEG 2000)
  [ -n "$FFL" ] && addlib ffmpeg BL_WITH_FFMPEG "ffmpeg/include" "$FFL $ZLIB_A"
  [ -z "$ZLIB_A" ] && LIBLINK="$LIBLINK -lz"
  if [ -n "$FFL" ] && [ "$OS" = "Darwin" ]; then
    LIBLINK="$LIBLINK -framework CoreImage -framework OpenGL -framework VideoToolbox -framework CoreMedia -framework CoreVideo -liconv -lbz2"
  elif [ -n "$FFL" ]; then
    LIBLINK="$LIBLINK -ldl -lm"
  fi
  # GPU rendering needs both public headers and the shaderc archive. The Vulkan loader comes with the driver.
  SHADERC_A="shaderc/lib/libshaderc_combined.a"
  if [ -f "$LIBDIR/vulkan/include/vulkan/vulkan.h" ] &&
     [ -f "$LIBDIR/shaderc/include/shaderc/shaderc.h" ] &&
     [ -f "$LIBDIR/$SHADERC_A" ]; then
    addlib shaderc BL_WITH_VULKAN "shaderc/include vulkan/include" "$SHADERC_A"
  fi
  # Static libraries (manifold, openpgl) use TBB: list it again after them.
  LIBLINK="$LIBLINK $LIBDIR/tbb/lib/libtbb.$SOEXT"
  # Round 419 (ADR 0112): the allocator - BLENDITY_ALLOCATOR=system (the default on Linux and macOS: oneTBB's
  # allocator was measured on Windows only, and Blender never uses it on macOS) or tbbmalloc (Linux: oneTBB's scalable
  # allocator replaces malloc / new process-wide, as Blender's Linux build does; linked though nothing names it).
  XTRA="$LIBDIR/../../extra"
  ALLOC="${BLENDITY_ALLOCATOR:-system}"
  [ "$ALLOC" = auto ] && ALLOC=system
  [ "${BLENDITY_NO_TBBMALLOC:-0}" = 1 ] && ALLOC=system
  case "$ALLOC" in
    system) ;;
    tbbmalloc)
      if [ "$OS" = "Darwin" ]; then echo "[blendity] BLENDITY_ALLOCATOR=tbbmalloc: not on macOS (Blender doesn't use it there)"; exit 1; fi
      if [ -f "$LIBDIR/tbb/lib/libtbbmalloc_proxy.$SOEXT" ]; then
        LIBFLAGS="$LIBFLAGS -DBL_WITH_TBBMALLOC"
        LIBLINK="-Wl,--push-state,--no-as-needed $LIBDIR/tbb/lib/libtbbmalloc_proxy.$SOEXT -Wl,--pop-state $LIBLINK"
      fi ;;
    *) echo "[blendity] BLENDITY_ALLOCATOR=$ALLOC: not an allocator (system, tbbmalloc)"; exit 1 ;;
  esac
  # Tracy (a developer's profiler: BLENDITY_TRACY=1 only, never in a release; packaging/fetch_blender_libs.sh --extras).
  if [ "${BLENDITY_TRACY:-0}" = 1 ] && [ ! -f "$XTRA/tracy/public/TracyClient.cpp" ]; then
    echo "[blendity] BLENDITY_TRACY=1 but $XTRA/tracy isn't there (packaging/fetch_blender_libs.sh --extras): built without it"
  fi
  if [ "${BLENDITY_TRACY:-0}" = 1 ] && [ -f "$XTRA/tracy/public/TracyClient.cpp" ]; then
    LIBFLAGS="$LIBFLAGS -DBL_WITH_TRACY -DTRACY_ENABLE -DTRACY_ON_DEMAND -isystem $XTRA/tracy/public"
    EXTRA_C_SRC="$EXTRA_C_SRC $XTRA/tracy/public/TracyClient.cpp"
    LIBLINK="$LIBLINK -lpthread -ldl"
  fi
  # ABI settings the libraries were built with (blender/build_files/build_environment/cmake).
  # (Jolt only enables JPH_FLOATING_POINT_EXCEPTIONS_ENABLED for MSVC builds; a
  # mismatch makes its version check abort at start-up - see JoltConfig.cmake.)
  LIBFLAGS="$LIBFLAGS -DMANIFOLD_PAR=1 -DJPH_SHARED_LIBRARY -DJPH_DOUBLE_PRECISION"
  LIBFLAGS="$LIBFLAGS -DJPH_CROSS_PLATFORM_DETERMINISTIC -DJPH_USE_CPU_COMPUTE -DJPH_OBJECT_STREAM"
  [ "$LIBPLAT" != linux_x64 ] || LIBFLAGS="$LIBFLAGS -DJPH_USE_SSE4_1 -DJPH_USE_SSE4_2 -msse4.2 -mpopcnt"
  FLAGS="$FLAGS $LIBFLAGS"
  # The libraries link the shared C++ runtime, so the executables must too; they
  # find the libraries in ./lib next to themselves.
  LIBS="${LIBS/ -static-libstdc++ -static-libgcc/} $LIBLINK -Wl,-rpath,\$ORIGIN/lib"
  [ "$OS" = "Darwin" ] && LIBS="${LIBS/\$ORIGIN/@executable_path}"
  # Transitive runtime libraries for the linker (OpenEXR -> OpenJPH, Embree -> SYCL runtime).
  [ "$OS" = "Darwin" ] || LIBS="$LIBS -Wl,-rpath-link,$LIBDIR/openjph/lib:$LIBDIR/dpcpp/lib:$LIBDIR/tbb/lib:$LIBDIR/imath/lib"
  echo "[blendity] Using Blender libraries from $LIBDIR:$LIBDIRS - the allocator: $ALLOC"
else
  echo "[blendity] Dependency-free build (target $TARGET_TRIPLE)"
fi

# --- NVIDIA OptiX (task 0169, ADR 0054) ----------------------------------------------------------------------
# The kernel's PTX is committed (src/render/optix/optix_kernel_ptx.h), so a build needs only OptiX's host headers:
# OPTIX_ROOT_DIR, or - only when BLENDITY_FETCH_OPTIX=1 (CI) - NVIDIA's public optix-dev headers at a pinned tag,
# fetched into build/optix/sdk (the builder takes them from NVIDIA under NVIDIA's terms; nothing NVIDIA's is
# committed). At run time only NVIDIA's driver is needed (libcuda and libnvoptix, loaded by cuew and optixInit).
# Linux only (macOS has no NVIDIA driver); BLENDITY_NO_OPTIX=1 leaves it out.
OPTIX_SRC=""
OPTIX_DEV_TAG=v9.1.0  # (the same tag as build.bat's and the committed PTX's OptiX version: change them together)
if [ "$OS" = "Linux" ] && [ "${BLENDITY_NO_OPTIX:-0}" != 1 ] && [ -f src/render/optix/optix_kernel_ptx.h ]; then
  if [ -z "${OPTIX_ROOT_DIR:-}" ] && [ "${BLENDITY_FETCH_OPTIX:-0}" = 1 ] && [ ! -f build/optix/sdk/include/optix.h ]; then
    git clone --quiet --depth 1 --branch "$OPTIX_DEV_TAG" https://github.com/NVIDIA/optix-dev.git build/optix/sdk || echo "[blendity] Fetching NVIDIA's OptiX headers $OPTIX_DEV_TAG failed"
  fi
  if [ -z "${OPTIX_ROOT_DIR:-}" ] && [ -f build/optix/sdk/include/optix.h ]; then OPTIX_ROOT_DIR="$PWD/build/optix/sdk"; fi
  if [ -f "${OPTIX_ROOT_DIR:-/nonexistent}/include/optix.h" ]; then
    FLAGS="$FLAGS -DBL_WITH_OPTIX -I$OPTIX_ROOT_DIR/include -Isrc/render/optix -Iextern/cuew/include"
    OPTIX_SRC="extern/cuew/src/cuew.c"
    LIBS="$LIBS -ldl"
    echo "[blendity] With NVIDIA OptiX: its headers from $OPTIX_ROOT_DIR, the kernel from src/render/optix"
  fi
  # A build that asked for the fetch (CI, the release) must have OptiX: else it would ship without it, quietly.
  if [ -z "$OPTIX_SRC" ] && [ "${BLENDITY_FETCH_OPTIX:-0}" = 1 ]; then
    echo "[blendity] BLENDITY_FETCH_OPTIX=1 but OptiX isn't built in (no headers): stopping"
    exit 1
  fi
fi

OBJ="build/obj_${CONFIG}_$(echo "$OS" | tr '[:upper:]' '[:lower:]')$([ "$USE_LIBS" = 1 ] && echo _libs || true)"
mkdir -p "$OBJ" "$OUT"
# License texts and notices travel with the binaries (licenses/README.md).
rm -rf "$OUT/licenses" && cp -r licenses "$OUT/licenses"
RTC_ROOT=""
if [ -z "${BLENDITY_NO_LIBS:-}" ] && [ -n "${BLENDITY_RTC_ROOT:-}" ]; then
  RTC_ROOT="$(cd "$BLENDITY_RTC_ROOT" && pwd)"
  if [ "$OS" = Darwin ]; then
    rtc_libs=("$RTC_ROOT"/lib/libdatachannel*.dylib)
    rtc_rpath='@executable_path/lib'
  else
    rtc_libs=("$RTC_ROOT"/lib/libdatachannel.so*)
    rtc_rpath='$ORIGIN/lib'
  fi
  for needed in "$RTC_ROOT/include/rtc/rtc.h" "${rtc_libs[@]}" "$RTC_ROOT/LICENSE" "$RTC_ROOT"/share/licenses/*.txt; do
    if [ ! -f "$needed" ]; then echo "[blendity] Missing RTC SDK file: $needed" >&2; exit 1; fi
  done
  export CPATH="$RTC_ROOT/include${CPATH:+:$CPATH}"
  export LIBRARY_PATH="$RTC_ROOT/lib${LIBRARY_PATH:+:$LIBRARY_PATH}"
  FLAGS="$FLAGS -DBL_WITH_DATACHANNEL"
  LIBS="${LIBS/ -static-libstdc++ -static-libgcc/} -ldatachannel -Wl,-rpath,$rtc_rpath"
  mkdir -p "$OUT/lib/libdatachannel-notices"
  cp -a "${rtc_libs[@]}" "$OUT/lib/"
  cp "$RTC_ROOT/LICENSE" "$RTC_ROOT"/share/licenses/*.txt "$OUT/lib/libdatachannel-notices/"
fi
# Full and dependency-free executables ship together. Preserve notices with the runtime between builds.
if [ -d "$OUT/lib/libdatachannel-notices" ]; then
  cp -R "$OUT/lib/libdatachannel-notices" "$OUT/licenses/libdatachannel"
fi
# Objects are only rebuilt when sources change, so a change of compiler flags
# (e.g. a library's ABI defines) must start the object folder afresh.
if [ "$(cat "$OBJ/flags.txt" 2>/dev/null)" != "$TARGET_TRIPLE $CXX $FLAGS $RTC_ROOT" ]; then
  rm -f "$OBJ"/*.o
  echo "$TARGET_TRIPLE $CXX $FLAGS $RTC_ROOT" > "$OBJ/flags.txt"
fi

QUADRIFLOW_SRC=""
if [ "$USE_QUADRIFLOW" = 1 ]; then  # (the sources CMake lists: main.cpp and post-solver.cpp - a Ceres tool - are not built)
  QUADRIFLOW_SRC="$(for f in adjacent-matrix dedge hierarchy loader localsat merge-vertex optimizer parametrizer parametrizer-flip parametrizer-int parametrizer-mesh parametrizer-scale parametrizer-sing subdivide; do echo extern/quadriflow/src/$f.cpp; done) $(for f in arg_parser base color lp_base lp_skeleton random bits/windows; do echo extern/quadriflow/3rd/lemon-1.3.1/lemon/$f.cc; done)"
fi
LIB_SRC="$(ls src/core/*.cpp src/image/*.cpp src/render/*.cpp src/scene/*.cpp src/texture/*.cpp src/editor/*.cpp src/research/*.cpp src/deps/*.cpp 2>/dev/null) extern/ufbx/ufbx.c extern/monocypher/monocypher.c extern/monocypher/optional/monocypher-ed25519.c extern/sky/source/sky_hosek.cpp extern/sky/source/sky_multiple_scattering.cpp $PLATFORM_SRC $OPTIX_SRC $QUADRIFLOW_SRC"
# Blender's libc_compat: the -ffast-math math symbols newer glibc dropped that its prebuilt static codecs (FFmpeg's
# x265) still call (Linux only; empty elsewhere).
[ "$USE_LIBS" = 1 ] && [ "$OS" != "Darwin" ] && LIB_SRC="$LIB_SRC extern/libc_compat/libc_compat.c"
LIB_SRC="$LIB_SRC $EXTRA_C_SRC"  # (round 419: Tracy's client, when asked for)

# Optional Auto Collider providers arrive in separate rounds.
STRESS_SRC="stress/stress_main.cpp"
TEST_SRC="$(ls tests/*.cpp)"
for src in src/scene/ac123/*.cpp src/editor/ac123/*.cpp src/{scene,editor,render}/vg124/*.cpp src/{scene,editor}/ll125/ll125_*.cpp src/{image,texture}/artist126/a126_*.cpp src/{editor,image,texture}/artist126/*/a126_*.cpp; do
  [ ! -f "$src" ] || LIB_SRC+=" $src"
done
for src in tests/ac123/test_*.cpp tests/vg124/{journeys,baked,accessibility}/*.cpp; do
  [ ! -f "$src" ] || TEST_SRC+=" $src"
done
[ ! -f stress/ac123/stress_ac123.cpp ] || STRESS_SRC+=" stress/ac123/stress_ac123.cpp"

for src in stress/vg124/*.cpp stress/artist126/*/a126_*.cpp; do
  [ ! -f "$src" ] || STRESS_SRC+=" $src"
done
FLAGS+=" -I$OBJ"
for src in tests/vg124/test_[0-9][0-9][0-9][0-9].cpp; do
  [ -f "$src" ] || continue
  TEST_SRC+=" $src"
  id="${src##*_}"
  echo "VG124_TEST(${id%.cpp})"
done > "$OBJ/vg124_groups.inc"
for src in tests/ll125/test_[0-9][0-9][0-9][0-9].cpp; do
  [ -f "$src" ] || continue
  TEST_SRC+=" $src"
  id="${src##*_}"
  echo "LL125_TEST(${id%.cpp})"
done > "$OBJ/ll125_groups.inc"
for dir in tests/artist126/*; do
  registered=
  for src in "$dir"/a126_*.cpp; do
    [ -f "$src" ] || continue
    TEST_SRC+=" $src"
    [ -z "$registered" ] || continue
    echo "A126_TEST(${dir##*/})"
    registered=1
  done
done > "$OBJ/a126_groups.inc"

# The Workshop rounds land their *.cpp providers separately. Recompile the
# two dispatch tables when a provider appears or disappears in this tree.
SOURCE_ROUNDS="$OBJ/source_rounds"
for stem in source1_model source1_map source2_model source2_map; do
  [ ! -f "src/scene/$stem.cpp" ] || echo "$stem"
done > "$SOURCE_ROUNDS.new"
for stem in test_source_content test_source1_model test_source1_map test_source2_model test_source2_map test_source_workshop; do
  [ ! -f "tests/$stem.cpp" ] || echo "$stem" >> "$SOURCE_ROUNDS.new"
done
echo "$TEST_SRC $STRESS_SRC" >> "$SOURCE_ROUNDS.new"
if cmp -s "$SOURCE_ROUNDS.new" "$SOURCE_ROUNDS"; then
  rm "$SOURCE_ROUNDS.new"
else
  mv "$SOURCE_ROUNDS.new" "$SOURCE_ROUNDS"
fi

compile() {  # src -> object path (only rebuilds when the source or any header is newer)
  local src="$1"
  local obj="$OBJ/$(echo "$src" | tr '/' '_').o"
  local newest_header
  newest_header="$(ls -t src/*/*.h src/*/*/*.h src/*/artist126/*/*.h extern/*.hh 2>/dev/null | head -1 || true)"  # (src/render/optix/: the committed PTX)
  case "$src" in  # (round 512: a test or stress source also depends on its own headers - a helper changed there left its objects stale)
    tests/*) newest_header="$(ls -t "$newest_header" tests/*.h tests/artist126/*/*.h tests/ll125/*.h tests/vg124/*.h tests/vg124/*/*.h tests/fixtures/*.h 2>/dev/null | head -1 || true)" ;;
    stress/*) newest_header="$(ls -t "$newest_header" stress/*.inc stress/artist126/*/*.h stress/vg124/*.h tests/fixtures/*.h 2>/dev/null | head -1 || true)" ;;
  esac
  local dispatch_dependency=""
  case "$src" in src/scene/source_content.cpp|tests/test_main.cpp|tests/ac123/test_build.cpp|tests/vg124/test_1013.cpp|stress/stress_main.cpp) dispatch_dependency="$SOURCE_ROUNDS" ;; esac
  if [ ! -f "$obj" ] || [ "$src" -nt "$obj" ] || [ "$newest_header" -nt "$obj" ] || [ "$dispatch_dependency" -nt "$obj" ]; then
    local extra=""
    case "$src" in *.mm) extra="-fobjc-arc" ;; esac
    echo "  compiling $src"
    case "$src" in
      *.c) ${CC:-cc} -O2 -Iextern/cuew/include -Iextern/monocypher $CEXTRA -c "$src" -o "$obj" ;;  # ufbx is C99 (cuew too, task 0169)
      *) $CXX $FLAGS $extra -c "$src" -o "$obj" ;;
    esac
  fi
}
export -f compile
export CXX FLAGS OBJ CEXTRA SOURCE_ROUNDS

echo "[blendity] Compiling ($CONFIG, $OS, $JOBS jobs)..."
ALL_SRC="$LIB_SRC src/app/main.cpp $STRESS_SRC $TEST_SRC"
echo $ALL_SRC | tr ' ' '\n' | xargs -P "$JOBS" -I{} bash -c 'compile "$@"' _ {}

lib_objs() {
  for s in $LIB_SRC; do printf '%s ' "$OBJ/$(echo "$s" | tr '/' '_').o"; done
}
link() {  # main-sources output-name
  echo "[blendity] Linking $2"
  local objs=""
  for s in $1; do objs="$objs $OBJ/$(echo "$s" | tr '/' '_').o"; done
  $CXX $FLAGS $(lib_objs) $objs -o "$OUT/$2" $LIBS
}

case "$TARGET" in
  app|all) link src/app/main.cpp "${BLENDITY_APP:-Blendity}" ;;  # (BLENDITY_APP=Blendity-full: the full build of an install, task 0080)
esac
case "$TARGET" in
  stress|all) link "$STRESS_SRC" blendity_stress ;;
esac
case "$TARGET" in
  tests|all) link "$TEST_SRC" blendity_tests ;;
esac

if [ "$USE_LIBS" = 1 ]; then
  # Ship the shared libraries (release only: no debug, SYCL-device or Python files). OpenImageDenoise's CUDA and HIP
  # modules go too (task 0094), but never a Git LFS pointer a clone didn't fetch: files over 4 KB (or links).
  mkdir -p "$OUT/lib"
  for d in $LIBDIRS imath openjph dpcpp; do
    [ -d "$LIBDIR/$d/lib" ] || continue
    find "$LIBDIR/$d/lib" -maxdepth 1 -name "*.$SOEXT*" ! -name "*_d.*" ! -name "*debug*" ! -name "*_sycl*" \
      \( -type l -o -size +4k \) -exec cp -a {} "$OUT/lib/" \;
  done
  # Linux: Blender's libraries need a C++ runtime as new as the compiler they were built with (GCC 14's); the one this
  # build linked travels in lib/ too, so the program runs on a system whose own is older (an AppImage on Ubuntu 22.04).
  if [ "$OS" != "Darwin" ]; then
    for so in libstdc++.so.6 libgcc_s.so.1; do
      f="$($CXX -print-file-name=$so)"
      [ -f "$f" ] && cp -L "$f" "$OUT/lib/$so"
    done
  fi
  # Blender's colour management config (OpenColorIO views: AgX, Filmic, ...).
  OCIO_CFG="../blender/release/datafiles/colormanagement"
  if [ -d "$LIBDIR/opencolorio" ] && [ -f "$OCIO_CFG/config.ocio" ]; then
    mkdir -p "$OUT/datafiles"
    cp -r "$OCIO_CFG" "$OUT/datafiles/"
  fi
fi

# Task 0211: the GPU shaders compiled now into "shaders" beside the editor, once its libraries are beside it too. Only
# the build with Blender's libraries has a GPU path; BLENDITY_NO_WARM=1 skips it; without a card the first GPU view
# compiles them, as before.
if [ "$USE_LIBS" = 1 ] && [ -z "${BLENDITY_NO_WARM:-}" ] && { [ "$TARGET" = "app" ] || [ "$TARGET" = "all" ]; }; then
  rm -rf "$OUT/shaders"
  if "$OUT/${BLENDITY_APP:-Blendity}" --warm-shaders "$OUT/shaders"; then echo "[blendity] GPU shaders compiled into $OUT/shaders"
  else echo "[blendity] No GPU shaders compiled ahead (no card opened): the first GPU view compiles them."; fi
fi

if [ "$OS" = "Darwin" ] && { [ "$TARGET" = "app" ] || [ "$TARGET" = "all" ]; }; then
  # Wrap the editor in a minimal .app bundle so it can be double-clicked in Finder.
  APP="$OUT/Blendity.app/Contents"
  mkdir -p "$APP/MacOS" "$APP/Resources"
  rm -rf "$APP/Resources/licenses"
  cp -R "$OUT/licenses" "$APP/Resources/licenses"
  # Both programs of an install (task 0080): Blendity, which starts, and Blendity-full when it was built.
  for exe in Blendity Blendity-full; do [ -f "$OUT/$exe" ] && cp "$OUT/$exe" "$APP/MacOS/$exe"; done
  # Blender's libraries and the colour config beside the program inside the bundle (its rpath is
  # @executable_path/lib; executable_dir() finds datafiles/ there).
  rm -rf "$APP/MacOS/lib" "$APP/MacOS/datafiles" "$APP/MacOS/shaders"
  [ -d "$OUT/lib" ] && cp -R "$OUT/lib" "$APP/MacOS/lib"
  [ -d "$OUT/datafiles" ] && cp -R "$OUT/datafiles" "$APP/MacOS/datafiles"
  [ -d "$OUT/shaders" ] && cp -R "$OUT/shaders" "$APP/MacOS/shaders"
  BUNDLE_VERSION="$(tr -d ' \r\n' < VERSION)"  # (VERSION's number: task 0081)
  cat > "$APP/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
  <key>CFBundleName</key><string>Blendity</string>
  <key>CFBundleIdentifier</key><string>org.blendity.editor</string>
  <key>CFBundleExecutable</key><string>Blendity</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>CFBundleShortVersionString</key><string>$BUNDLE_VERSION</string>
  <key>NSHighResolutionCapable</key><true/>
</dict></plist>
PLIST
  echo "[blendity] Built $OUT/Blendity.app"
fi
echo "[blendity] Done. Binaries are in $OUT/"
