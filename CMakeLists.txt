cmake_minimum_required(VERSION 3.24)
project(RiverRaidLauncher VERSION 1.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(RR_BUILD_APP "Build the SDL3 launcher/runtime" ON)
option(RR_BUILD_TOOLS "Build headless test tools" ON)

if(MSVC)
  add_compile_options(/W4 /permissive- /utf-8 /wd4324)
  add_compile_definitions(_CRT_SECURE_NO_WARNINGS NOMINMAX)
else()
  add_compile_options(-Wall -Wextra)
endif()

# --- emulation core (no external dependencies) ------------------------------
add_library(rr_core STATIC
  src/core/cpu6502.cpp
  src/core/tia.cpp
  src/core/atari2600.cpp
  src/core/rom.cpp
  src/core/palette.cpp
)
target_include_directories(rr_core PUBLIC src)

if(RR_BUILD_TOOLS)
  add_executable(rr_headless tools/headless_main.cpp)
  target_link_libraries(rr_headless PRIVATE rr_core)
endif()

if(RR_BUILD_APP)
  include(cmake/Dependencies.cmake)
  add_subdirectory(src/app)
endif()
