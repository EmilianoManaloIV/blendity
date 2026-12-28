# Blendity - optional CMake build (the build.bat / build.sh scripts need no CMake).
#   cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --parallel
cmake_minimum_required(VERSION 3.16)
# VERSION holds the one version number (task 0081); a new number reconfigures.
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" BL_VERSION_TEXT)
string(STRIP "${BL_VERSION_TEXT}" BL_VERSION_TEXT)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS VERSION)
project(Blendity VERSION ${BL_VERSION_TEXT} LANGUAGES C CXX)
if(APPLE)
  enable_language(OBJCXX)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()
# Single self-contained executables on Windows (static CRT; the DLL runtime when
# Blender's libraries are used, below).
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# --- Blender's prebuilt libraries (optional) ----------------------------------
# Same detection as build.bat / build.sh: when ../blender/lib/<platform> exists
# (projects.blender.org/blender/lib-<platform>), each library found enables its
# BL_WITH_* backend; otherwise the dependency-free code is used.
#   -DBLENDITY_NO_LIBS=ON   force the dependency-free build
#   -DBLENDITY_LIBDIR=path  use libraries from elsewhere
option(BLENDITY_NO_LIBS "Build without Blender's prebuilt libraries" OFF)
if(WIN32)
  set(_bl_plat windows_x64)
elseif(APPLE)
  set(_bl_plat macos_arm64)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64)$" AND CMAKE_SIZEOF_VOID_P EQUAL 8)
  set(_bl_plat linux_x64)
endif()
if(_bl_plat)
  set(_bl_default_libdir "${CMAKE_SOURCE_DIR}/../blender/lib/${_bl_plat}")
endif()
set(BLENDITY_LIBDIR "${_bl_default_libdir}" CACHE PATH "Blender library folder")
# Earlier configurations cached the automatic x64 directory even on ARM.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT _bl_plat AND BLENDITY_LIBDIR)
  get_filename_component(_bl_libdir_abs "${BLENDITY_LIBDIR}" ABSOLUTE)
  get_filename_component(_bl_x64_abs "${CMAKE_SOURCE_DIR}/../blender/lib/linux_x64" ABSOLUTE)
  if(_bl_libdir_abs STREQUAL _bl_x64_abs)
    set(BLENDITY_LIBDIR "")
  endif()
endif()
set(BLENDITY_USE_LIBS OFF)
if(NOT BLENDITY_NO_LIBS AND BLENDITY_LIBDIR AND EXISTS "${BLENDITY_LIBDIR}/tbb/include")
  set(BLENDITY_USE_LIBS ON)
endif()
set(BL_LIB_DEFS "")
set(BL_LIB_INCS "")
set(BL_LIB_LINK "")
set(BL_LIB_DIRS "")
# bl_lib(<folder> <define> INC <dirs...> WIN <libs...> UNIX <libs...>)  paths relative to the lib folder
function(bl_lib folder define)
  cmake_parse_arguments(A "" "" "INC;WIN;UNIX" ${ARGN})
  if(NOT EXISTS "${BLENDITY_LIBDIR}/${folder}")
    return()
  endif()
  set(_defs ${BL_LIB_DEFS} ${define})
  set(_incs ${BL_LIB_INCS})
  foreach(i ${A_INC})
    list(APPEND _incs "${BLENDITY_LIBDIR}/${i}")
  endforeach()
  set(_link ${BL_LIB_LINK})
  if(WIN32)
    set(_libs ${A_WIN})
  else()
    set(_libs ${A_UNIX})
  endif()
  foreach(l ${_libs})
    string(REPLACE "@SO@" "${CMAKE_SHARED_LIBRARY_SUFFIX}" l "${l}")
    list(APPEND _link "${BLENDITY_LIBDIR}/${l}")
  endforeach()
  set(BL_LIB_DEFS ${_defs} PARENT_SCOPE)
  set(BL_LIB_INCS ${_incs} PARENT_SCOPE)
  set(BL_LIB_LINK ${_link} PARENT_SCOPE)
  set(BL_LIB_DIRS ${BL_LIB_DIRS} ${folder} PARENT_SCOPE)
endfunction()
if(BLENDITY_USE_LIBS)
  bl_lib(tbb BL_WITH_TBB INC tbb/include WIN tbb/lib/tbb12.lib UNIX tbb/lib/libtbb@SO@)
  bl_lib(embree BL_WITH_EMBREE INC embree/include WIN embree/lib/embree4.lib UNIX embree/lib/libembree4@SO@)
  bl_lib(openimagedenoise BL_WITH_OIDN INC openimagedenoise/include
         WIN openimagedenoise/lib/OpenImageDenoise.lib UNIX openimagedenoise/lib/libOpenImageDenoise@SO@)
  bl_lib(eigen BL_WITH_EIGEN INC eigen/include/eigen3)
  bl_lib(opensubdiv BL_WITH_OPENSUBDIV INC opensubdiv/include WIN opensubdiv/lib/osdCPU.lib UNIX opensubdiv/lib/libosdCPU@SO@)
  bl_lib(openexr BL_WITH_OPENEXR INC openexr/include openexr/include/OpenEXR imath/include imath/include/Imath
         WIN openexr/lib/OpenEXR.lib openexr/lib/OpenEXRCore.lib openexr/lib/Iex.lib openexr/lib/IlmThread.lib imath/lib/Imath.lib
         UNIX openexr/lib/libOpenEXR@SO@ openexr/lib/libOpenEXRCore@SO@ openexr/lib/libIex@SO@ openexr/lib/libIlmThread@SO@
              imath/lib/libImath@SO@)
  bl_lib(opencolorio BL_WITH_OCIO INC opencolorio/include WIN opencolorio/lib/OpenColorIO.lib UNIX opencolorio/lib/libOpenColorIO@SO@)
  bl_lib(manifold BL_WITH_MANIFOLD INC manifold/include WIN manifold/lib/manifold.lib UNIX manifold/lib/libmanifold.a)
  bl_lib(meshoptimizer BL_WITH_MESHOPT INC meshoptimizer/include
         WIN meshoptimizer/lib/meshoptimizer.lib UNIX meshoptimizer/lib/libmeshoptimizer@SO@)
  bl_lib(openpgl BL_WITH_OPENPGL INC openpgl/include WIN openpgl/lib/openpgl.lib UNIX openpgl/lib/libopenpgl.a)
  bl_lib(jolt BL_WITH_JOLT INC jolt/include WIN jolt/lib/Jolt.lib UNIX jolt/lib/libJolt@SO@)
  bl_lib(jpeg BL_WITH_LIBJPEG INC jpeg/include WIN jpeg/lib/libjpeg.lib UNIX jpeg/lib/libjpeg.a)
  bl_lib(png BL_WITH_LIBPNG INC png/include zlib/include WIN png/lib/libpng.lib zlib/lib/libz_st.lib
         UNIX png/lib/libpng.a zlib/lib/libz.a)
  bl_lib(zstd BL_WITH_ZSTD INC zstd/include WIN zstd/lib/zstd_static.lib UNIX zstd/lib/libzstd.a)
  # Video files (task 0077, ADR 0032): Blender's FFmpeg - DLLs on Windows, static with its codecs elsewhere, in
  # Blender's link order (platform_unix.cmake, platform_apple.cmake), then OpenJPEG and zlib.
  set(_ff "")
  foreach(c avformat avcodec swscale swresample avutil mp3lame opus theoraenc theoradec theora vorbisenc vorbisfile vorbis ogg vpx x264 x265 aom)
    if(EXISTS "${BLENDITY_LIBDIR}/ffmpeg/lib/lib${c}.a")
      list(APPEND _ff ffmpeg/lib/lib${c}.a)
    endif()
  endforeach()
  if(EXISTS "${BLENDITY_LIBDIR}/openjpeg/lib/libopenjp2.a")
    list(APPEND _ff openjpeg/lib/libopenjp2.a)
  endif()
  if(WIN32 OR _ff)  # (a partial checkout without the static libraries: no FFmpeg, as build.sh)
    bl_lib(ffmpeg BL_WITH_FFMPEG INC ffmpeg/include
           WIN ffmpeg/lib/avformat.lib ffmpeg/lib/avcodec.lib ffmpeg/lib/swscale.lib ffmpeg/lib/avutil.lib
           UNIX ${_ff} zlib/lib/libz.a)
  endif()
  # GPU rendering needs both public headers and the shaderc link library. The Vulkan loader comes with the driver.
  if(WIN32)
    set(_shaderc_lib shaderc/lib/shaderc_shared.lib)
  else()
    set(_shaderc_lib shaderc/lib/libshaderc_combined.a)
  endif()
  if(EXISTS "${BLENDITY_LIBDIR}/vulkan/include/vulkan/vulkan.h"
      AND EXISTS "${BLENDITY_LIBDIR}/shaderc/include/shaderc/shaderc.h"
      AND EXISTS "${BLENDITY_LIBDIR}/${_shaderc_lib}")
    bl_lib(shaderc BL_WITH_VULKAN INC shaderc/include vulkan/include WIN ${_shaderc_lib} UNIX ${_shaderc_lib})
  endif()
  # Static libraries (manifold, openpgl) use TBB: list it again after them.
  if(NOT WIN32)
    list(APPEND BL_LIB_LINK "${BLENDITY_LIBDIR}/tbb/lib/libtbb${CMAKE_SHARED_LIBRARY_SUFFIX}")
  endif()
  if(APPLE AND _ff)  # (FFmpeg's system frameworks, as Blender's platform_apple.cmake)
    list(APPEND BL_LIB_LINK "-framework CoreImage" "-framework OpenGL" "-framework VideoToolbox" "-framework CoreMedia"
         "-framework CoreVideo" iconv bz2)
  elseif(UNIX AND _ff)
    list(APPEND BL_LIB_LINK dl m)
  endif()
  # ABI settings the libraries were built with (blender/build_files/build_environment/cmake).
  # Jolt enables floating-point exceptions only in its MSVC builds; a mismatch
  # makes its version check abort at start-up.
  list(APPEND BL_LIB_DEFS MANIFOLD_PAR=1 JPH_SHARED_LIBRARY JPH_DOUBLE_PRECISION JPH_CROSS_PLATFORM_DETERMINISTIC
       JPH_USE_CPU_COMPUTE JPH_OBJECT_STREAM)
  if(WIN32)
    list(APPEND BL_LIB_DEFS IMATH_DLL OPENEXR_DLL JPH_FLOATING_POINT_EXCEPTIONS_ENABLED JPH_USE_SSE4_1 JPH_USE_SSE4_2)
  elseif(_bl_plat STREQUAL "linux_x64")
    list(APPEND BL_LIB_DEFS JPH_USE_SSE4_1 JPH_USE_SSE4_2)
  endif()
  # The libraries use the DLL / shared C++ runtime.
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
  message(STATUS "Blendity: using Blender libraries from ${BLENDITY_LIBDIR}: ${BL_LIB_DIRS}")
else()
  message(STATUS "Blendity: dependency-free build (BLENDITY_NO_LIBS, or no ${BLENDITY_LIBDIR})")
endif()

file(GLOB BLENDITY_SOURCES CONFIGURE_DEPENDS
  src/core/*.cpp src/image/*.cpp src/render/*.cpp src/scene/*.cpp src/scene/ac123/*.cpp src/editor/ac123/*.cpp
  src/image/artist126/a126_*.cpp src/texture/artist126/a126_*.cpp
  src/editor/artist126/*/a126_*.cpp src/image/artist126/*/a126_*.cpp src/texture/artist126/*/a126_*.cpp
  src/scene/ll125/ll125_*.cpp src/editor/ll125/ll125_*.cpp
  src/scene/vg124/*.cpp src/editor/vg124/*.cpp src/render/vg124/*.cpp
  src/texture/*.cpp src/editor/*.cpp src/research/*.cpp src/deps/*.cpp)
# Blender's own bundled dependencies (extern/README.md)
list(APPEND BLENDITY_SOURCES extern/ufbx/ufbx.c extern/monocypher/monocypher.c
  extern/monocypher/optional/monocypher-ed25519.c extern/sky/source/sky_hosek.cpp extern/sky/source/sky_multiple_scattering.cpp)
# QuadriFlow (task 0241, ADR 0077): Blender's bundled copy, compiled when Eigen is among the libraries.
set(BL_QUADRIFLOW_INCS "")
if("BL_WITH_EIGEN" IN_LIST BL_LIB_DEFS)
  list(APPEND BLENDITY_SOURCES
    extern/quadriflow/src/adjacent-matrix.cpp
    extern/quadriflow/src/dedge.cpp
    extern/quadriflow/src/hierarchy.cpp
    extern/quadriflow/src/loader.cpp
    extern/quadriflow/src/localsat.cpp
    extern/quadriflow/src/merge-vertex.cpp
    extern/quadriflow/src/optimizer.cpp
    extern/quadriflow/src/parametrizer.cpp
    extern/quadriflow/src/parametrizer-flip.cpp
    extern/quadriflow/src/parametrizer-int.cpp
    extern/quadriflow/src/parametrizer-mesh.cpp
    extern/quadriflow/src/parametrizer-scale.cpp
    extern/quadriflow/src/parametrizer-sing.cpp
    extern/quadriflow/src/subdivide.cpp
    extern/quadriflow/3rd/lemon-1.3.1/lemon/arg_parser.cc
    extern/quadriflow/3rd/lemon-1.3.1/lemon/base.cc
    extern/quadriflow/3rd/lemon-1.3.1/lemon/color.cc
    extern/quadriflow/3rd/lemon-1.3.1/lemon/lp_base.cc
    extern/quadriflow/3rd/lemon-1.3.1/lemon/lp_skeleton.cc
    extern/quadriflow/3rd/lemon-1.3.1/lemon/random.cc
    extern/quadriflow/3rd/lemon-1.3.1/lemon/bits/windows.cc
  )
  list(APPEND BL_LIB_DEFS BL_WITH_QUADRIFLOW _USE_MATH_DEFINES)
  if(WIN32)
    list(APPEND BL_LIB_DEFS WIN32 __TBB_NO_IMPLICIT_LINKAGE)  # (LEMON keys on Blender's WIN32 define; TBB's headers must not auto-link)
  endif()
  set(BL_QUADRIFLOW_INCS extern/quadriflow/src extern/quadriflow/3rd/pcg32 extern/quadriflow/3rd/lemon-1.3.1 extern/quadriflow/lemon_gen)
endif()

if(WIN32)
  list(APPEND BLENDITY_SOURCES src/platform/platform_win32.cpp)
elseif(APPLE)
  list(APPEND BLENDITY_SOURCES src/platform/platform_cocoa.mm)
  set_source_files_properties(src/platform/platform_cocoa.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
else()
  list(APPEND BLENDITY_SOURCES src/platform/platform_x11.cpp)
endif()

add_library(blendity_engine STATIC ${BLENDITY_SOURCES})
# The build's identity (task 0079): VERSION's number (read at the top), and CI's release tag (BLENDITY_BUILD) or "dev".
set(BL_BUILD_ID "$ENV{BLENDITY_BUILD}")
if(NOT BL_BUILD_ID)
  set(BL_BUILD_ID dev)
endif()
target_compile_definitions(blendity_engine PUBLIC BL_VERSION_NUMBER=${BL_VERSION_TEXT} BL_BUILD=${BL_BUILD_ID})
# glibc's dropped -ffast-math symbols for the static codecs: as objects on every executable's own link line (in the
# static library above nothing of Blendity's would pull them in before the codecs ask).
if(BLENDITY_USE_LIBS AND UNIX AND NOT APPLE)
  add_library(blendity_libc_compat OBJECT extern/libc_compat/libc_compat.c)
  target_link_libraries(blendity_engine INTERFACE $<TARGET_OBJECTS:blendity_libc_compat>)
endif()
find_package(Threads REQUIRED)
target_link_libraries(blendity_engine PUBLIC Threads::Threads)
target_include_directories(blendity_engine PUBLIC extern/sky/include ${BL_QUADRIFLOW_INCS} PRIVATE extern/monocypher)
if(BLENDITY_USE_LIBS)
  target_compile_definitions(blendity_engine PUBLIC ${BL_LIB_DEFS})
  target_include_directories(blendity_engine SYSTEM PUBLIC ${BL_LIB_INCS})
  target_link_libraries(blendity_engine PUBLIC ${BL_LIB_LINK})
  if(NOT WIN32 AND NOT APPLE)
    if(_bl_plat STREQUAL "linux_x64")
      target_compile_options(blendity_engine PUBLIC -msse4.2 -mpopcnt)
    endif()
    # Transitive runtime libraries (OpenEXR -> OpenJPH, Embree -> SYCL runtime),
    # and the deployed copies in ./lib next to the executables.
    target_link_options(blendity_engine PUBLIC
      "-Wl,-rpath-link,${BLENDITY_LIBDIR}/openjph/lib:${BLENDITY_LIBDIR}/dpcpp/lib:${BLENDITY_LIBDIR}/tbb/lib:${BLENDITY_LIBDIR}/imath/lib"
      "-Wl,-rpath,\$ORIGIN/lib")
  endif()
  # Run from the build folder: the libraries' runtime files sit next to the executables.
  if(WIN32)
    file(GLOB _bl_dlls "${BLENDITY_LIBDIR}/*/bin/*.dll")
    foreach(d ${_bl_dlls})
      get_filename_component(n "${d}" NAME)
      get_filename_component(dir "${d}" DIRECTORY)
      get_filename_component(dir "${dir}" DIRECTORY)
      get_filename_component(pkg "${dir}" NAME)
      list(FIND BL_LIB_DIRS "${pkg}" _used)
      # OpenImageDenoise's CUDA and HIP modules go too (task 0094), never a Git LFS pointer (a few hundred bytes).
      file(SIZE "${d}" _size)
      if((_used GREATER -1 OR pkg MATCHES "^(imath|openjph|dpcpp)$") AND NOT n MATCHES "(_d\.|_d_|debug|_sycl|eigen_|malloc_proxy)"
         AND _size GREATER 4096)
        file(COPY "${d}" DESTINATION "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")
      endif()
    endforeach()
  endif()
endif()
if(MSVC)
  target_compile_options(blendity_engine PUBLIC /W3 /utf-8 /permissive- /Zc:__cplusplus)
  target_compile_definitions(blendity_engine PUBLIC NOMINMAX _CRT_SECURE_NO_WARNINGS)
  target_link_libraries(blendity_engine PUBLIC user32 gdi32 shell32 comdlg32 ole32 winhttp winmm ws2_32)
elseif(APPLE)
  target_compile_options(blendity_engine PUBLIC -Wall -Wextra -Wno-unused-parameter)
  target_link_libraries(blendity_engine PUBLIC "-framework Cocoa" "-framework QuartzCore" iconv)  # (iconv: Shift-JIS text, task 0136)
else()
  target_compile_options(blendity_engine PUBLIC -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)
  find_package(X11 REQUIRED)
  target_include_directories(blendity_engine PUBLIC ${X11_INCLUDE_DIR})
  target_link_libraries(blendity_engine PUBLIC ${X11_LIBRARIES})
endif()

add_executable(Blendity WIN32 src/app/main.cpp)
target_link_libraries(Blendity PRIVATE blendity_engine)
if(MSVC)
  # Keep a normal main() even with the WIN32 (no console) subsystem.
  target_link_options(Blendity PRIVATE /ENTRY:mainCRTStartup)
endif()

file(GLOB BL_AC123_STRESS CONFIGURE_DEPENDS stress/ac123/stress_ac123.cpp)
file(GLOB BL_VG124_STRESS CONFIGURE_DEPENDS stress/vg124/*.cpp)
file(GLOB BL_A126_STRESS CONFIGURE_DEPENDS stress/artist126/*/a126_*.cpp)
string(MD5 BL_STRESS_KEY "${BL_VG124_STRESS};${BL_A126_STRESS}")
add_executable(blendity_stress stress/stress_main.cpp ${BL_AC123_STRESS} ${BL_VG124_STRESS} ${BL_A126_STRESS})
# Refresh the optional stress entry when the provider arrives or leaves.
set_property(SOURCE stress/stress_main.cpp APPEND PROPERTY
  COMPILE_DEFINITIONS "BL_STRESS_${BL_STRESS_KEY}=1" "BL_AC123_STRESS=$<BOOL:${BL_AC123_STRESS}>")
target_link_libraries(blendity_stress PRIVATE blendity_engine)

file(GLOB BLENDITY_TEST_SOURCES CONFIGURE_DEPENDS tests/*.cpp tests/ac123/test_*.cpp
  tests/vg124/journeys/*.cpp tests/vg124/baked/*.cpp tests/vg124/accessibility/*.cpp)
file(GLOB BL_VG124_TESTS CONFIGURE_DEPENDS tests/vg124/test_[0-9][0-9][0-9][0-9].cpp)
set(BL_VG124_GROUPS "")
foreach(source IN LISTS BL_VG124_TESTS)
  get_filename_component(stem "${source}" NAME_WE)
  string(SUBSTRING "${stem}" 5 4 id)
  string(APPEND BL_VG124_GROUPS "VG124_TEST(${id})\n")
endforeach()
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/vg124_groups.inc" CONTENT "${BL_VG124_GROUPS}")
list(APPEND BLENDITY_TEST_SOURCES ${BL_VG124_TESTS})
file(GLOB BL_LL125_TESTS CONFIGURE_DEPENDS tests/ll125/test_[0-9][0-9][0-9][0-9].cpp)
set(BL_LL125_GROUPS "")
foreach(source IN LISTS BL_LL125_TESTS)
  get_filename_component(stem "${source}" NAME_WE)
  string(SUBSTRING "${stem}" 5 4 id)
  string(APPEND BL_LL125_GROUPS "LL125_TEST(${id})\n")
endforeach()
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/ll125_groups.inc" CONTENT "${BL_LL125_GROUPS}")
list(APPEND BLENDITY_TEST_SOURCES ${BL_LL125_TESTS})
file(GLOB BL_A126_TESTS CONFIGURE_DEPENDS tests/artist126/*/a126_*.cpp)
set(BL_A126_OWNERS "")
foreach(source IN LISTS BL_A126_TESTS)
  get_filename_component(dir "${source}" DIRECTORY)
  get_filename_component(owner "${dir}" NAME)
  list(APPEND BL_A126_OWNERS "${owner}")
endforeach()
list(REMOVE_DUPLICATES BL_A126_OWNERS)
list(SORT BL_A126_OWNERS)
set(BL_A126_GROUPS "")
foreach(owner IN LISTS BL_A126_OWNERS)
  string(APPEND BL_A126_GROUPS "A126_TEST(${owner})\n")
endforeach()
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/a126_groups.inc" CONTENT "${BL_A126_GROUPS}")
list(APPEND BLENDITY_TEST_SOURCES ${BL_A126_TESTS})
add_executable(blendity_tests ${BLENDITY_TEST_SOURCES})
target_include_directories(blendity_tests PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
# Refresh test dispatch when optional test sources appear or disappear.
string(MD5 BL_TEST_KEY "${BLENDITY_TEST_SOURCES}")
set_property(SOURCE tests/test_main.cpp tests/ac123/test_build.cpp APPEND PROPERTY COMPILE_DEFINITIONS "BL_TESTS_${BL_TEST_KEY}=1")

# Workshop sources also affect scene dispatch.
set(BL_WORKSHOP_ROUNDS)
foreach(source IN LISTS BLENDITY_SOURCES BLENDITY_TEST_SOURCES)
  if(source MATCHES "/(source[12]_(model|map)|test_source([12]_(model|map)|_content|_workshop))\\.cpp$")
    string(APPEND BL_WORKSHOP_ROUNDS "${source}\n")
  endif()
endforeach()
string(MD5 BL_WORKSHOP_ROUNDS_KEY "${BL_WORKSHOP_ROUNDS}")
set_property(SOURCE src/scene/source_content.cpp tests/test_main.cpp APPEND PROPERTY
  COMPILE_DEFINITIONS "BL_WORKSHOP_ROUNDS_${BL_WORKSHOP_ROUNDS_KEY}=1")
target_link_libraries(blendity_tests PRIVATE blendity_engine)

set(BLENDITY_RTC_ROOT "$ENV{BLENDITY_RTC_ROOT}" CACHE PATH "Optional libdatachannel 0.25.0 SDK")
if(BLENDITY_RTC_ROOT AND NOT BLENDITY_NO_LIBS)
  find_package(LibDataChannel 0.25.0 EXACT CONFIG REQUIRED PATHS "${BLENDITY_RTC_ROOT}" NO_DEFAULT_PATH)
  target_compile_definitions(blendity_engine PUBLIC BL_WITH_DATACHANNEL)
  target_link_libraries(blendity_engine PUBLIC LibDataChannel::LibDataChannel)
  file(GLOB rtc_notices "${BLENDITY_RTC_ROOT}/share/licenses/*.txt")
  if(NOT rtc_notices OR NOT EXISTS "${BLENDITY_RTC_ROOT}/LICENSE")
    message(FATAL_ERROR "Missing libdatachannel SDK license notices")
  endif()
  foreach(program Blendity blendity_tests blendity_stress)
    if(WIN32)
      add_custom_command(TARGET ${program} POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "$<TARGET_FILE:LibDataChannel::LibDataChannel>" "$<TARGET_FILE_DIR:${program}>")
    endif()
    add_custom_command(TARGET ${program} POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:${program}>/licenses/libdatachannel"
      COMMAND ${CMAKE_COMMAND} -E copy_if_different "${BLENDITY_RTC_ROOT}/LICENSE" ${rtc_notices}
        "$<TARGET_FILE_DIR:${program}>/licenses/libdatachannel" VERBATIM)
  endforeach()
endif()

enable_testing()
add_test(NAME unit_tests COMMAND blendity_tests WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})  # (fixtures and docs by relative path)
add_test(NAME stress_quick COMMAND blendity_stress --quick --out ${CMAKE_BINARY_DIR}/stress_results
         WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
