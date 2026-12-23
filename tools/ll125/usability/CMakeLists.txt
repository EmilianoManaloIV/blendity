cmake_minimum_required(VERSION 3.16)
project(LiveLinkJourneys LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
add_subdirectory("../../.." joined EXCLUDE_FROM_ALL)
add_executable(ll125_journeys measure.cpp)
target_link_libraries(ll125_journeys PRIVATE blendity_engine)
if(MSVC)
  # Match build.bat for the large test translation units built alongside the probe.
  target_compile_options(blendity_tests PRIVATE /bigobj)
  # The engine selects a static CRT for lightweight builds and DLL CRT with Blender libraries.
  get_target_property(engine_crt blendity_engine MSVC_RUNTIME_LIBRARY)
  set_property(TARGET ll125_journeys PROPERTY MSVC_RUNTIME_LIBRARY "${engine_crt}")
endif()
