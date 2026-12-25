cmake_minimum_required(VERSION 3.20)
project(VeylumaCamera LANGUAGES CXX)
include(FetchContent)
FetchContent_Declare(sdk
  URL https://github.com/microsoft/Windows-classic-samples/archive/434f6002bdf9cf9829406c3ff2b33387982d6168.zip
  SOURCE_SUBDIR Samples/Win7Samples/multimedia/directshow/baseclasses)
FetchContent_MakeAvailable(sdk)
set(base "${sdk_SOURCE_DIR}/Samples/Win7Samples/multimedia/directshow/baseclasses")
file(GLOB sources "${base}/*.cpp")
add_library(VeylumaCamera SHARED windows.cpp camera.def ${sources})
target_include_directories(VeylumaCamera PRIVATE "${base}")
target_compile_definitions(VeylumaCamera PRIVATE UNICODE _UNICODE _CRT_SECURE_NO_WARNINGS)
target_compile_options(VeylumaCamera PRIVATE /permissive /wd4996)
target_link_libraries(VeylumaCamera PRIVATE strmiids winmm ole32 oleaut32 uuid advapi32 user32 gdi32 msacm32 vfw32)
