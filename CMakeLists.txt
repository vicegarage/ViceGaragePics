cmake_minimum_required(VERSION 3.21)
project(ViceGaragePics CXX)

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "ViceGaragePics is x64 only (configure with -A x64)")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
# Static CRT: the game folder can hold its own vcruntime140.dll / msvcp140.dll,
# which a /MD build would pick up instead of the system ones.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# A VISE plugin: VISE (https://github.com/letilav0/VISE) loads the .asi from its plugins folder and hands it a table of
# calls, which external/vise/include/vise.h describes. Nothing of VISE is linked in.
add_library(ViceGaragePics SHARED
  src/main.cpp src/entry.cpp src/host.cpp src/family.cpp src/words.cpp src/words_table.cpp src/app.rc)
target_include_directories(ViceGaragePics PRIVATE
  src
  external/vise/include)
set_target_properties(ViceGaragePics PROPERTIES SUFFIX ".asi")
target_compile_options(ViceGaragePics PRIVATE /W4 /utf-8)

# cmake --install build --config Release --prefix dist
install(TARGETS ViceGaragePics RUNTIME DESTINATION .)
