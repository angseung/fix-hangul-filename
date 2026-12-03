cmake_minimum_required(VERSION 3.21)

project(
  fix_hangul_filename
  VERSION 1.0.0
  DESCRIPTION "Fix decomposed (NFD) Hangul file names to NFC"
  LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Executables (and DLLs, if any) in build/bin/.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

add_subdirectory(src)

include(CTest)
if(BUILD_TESTING)
  add_subdirectory(tests)
endif()
