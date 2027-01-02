# Linux build of audiopassthru (PipeWire backend).
# The Windows build keeps using audiopassthru.vcxproj; this file is ignored there.
cmake_minimum_required(VERSION 3.16)
project(fxaudiopassthru LANGUAGES CXX)

if(WIN32)
  message(FATAL_ERROR "On Windows build audiopassthru with audiopassthru.vcxproj")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(PkgConfig REQUIRED)
pkg_check_modules(PIPEWIRE REQUIRED IMPORTED_TARGET libpipewire-0.3)
find_package(Threads REQUIRED)

add_library(fxaudiopassthru STATIC src/linux/AudioPassthruPipeWire.cpp)
target_include_directories(fxaudiopassthru PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${CMAKE_CURRENT_SOURCE_DIR}/../dsp/include)
target_link_libraries(fxaudiopassthru PUBLIC PkgConfig::PIPEWIRE Threads::Threads)
target_compile_options(fxaudiopassthru PRIVATE -Wall -Wextra)

option(FXAUDIOPASSTHRU_BUILD_TEST "Build the fxpassthru_test command-line tool" ON)
if(FXAUDIOPASSTHRU_BUILD_TEST)
  add_executable(fxpassthru_test tools/fxpassthru_test.cpp)
  target_link_libraries(fxpassthru_test PRIVATE fxaudiopassthru)
endif()
