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

# ---------------------------------------------------------------------------
# Core library
# ---------------------------------------------------------------------------
add_library(
  fix_hangul_filename_core
  STATIC
  src/dir_comparer.cpp
  src/hangul_composer.cpp
  src/name_fixer.cpp
)

target_include_directories(
  fix_hangul_filename_core
  PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include
)

if(MSVC)
  target_compile_options(
    fix_hangul_filename_core
    PUBLIC /utf-8 /W4 /permissive-
  )
  target_compile_definitions(
    fix_hangul_filename_core
    PUBLIC UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN
  )
else()
  target_compile_options(
    fix_hangul_filename_core
    PRIVATE -Wall -Wextra -Wpedantic
  )
endif()

# ---------------------------------------------------------------------------
# Executable
# ---------------------------------------------------------------------------
add_executable(fix_hangul_filename src/main.cpp)
target_link_libraries(fix_hangul_filename PRIVATE fix_hangul_filename_core)
target_compile_definitions(
  fix_hangul_filename
  PRIVATE FIX_HANGUL_FILENAME_VERSION="${PROJECT_VERSION}"
)
# Match the repository name: fix-hangul-filename(.exe)
set_target_properties(
  fix_hangul_filename
  PROPERTIES OUTPUT_NAME fix-hangul-filename
)

if(WIN32)
  target_sources(fix_hangul_filename PRIVATE src/app.manifest)
endif()

# Directory comparison tool: compare-dirs(.exe)
add_executable(compare_dirs src/compare_dirs_main.cpp)
target_link_libraries(compare_dirs PRIVATE fix_hangul_filename_core)
target_compile_definitions(
  compare_dirs
  PRIVATE FIX_HANGUL_FILENAME_VERSION="${PROJECT_VERSION}"
)
set_target_properties(compare_dirs PROPERTIES OUTPUT_NAME compare-dirs)

if(WIN32)
  target_sources(compare_dirs PRIVATE src/app.manifest)
endif()

install(TARGETS fix_hangul_filename compare_dirs RUNTIME DESTINATION bin)

# ---------------------------------------------------------------------------
# Tests (GoogleTest + CTest)
# ---------------------------------------------------------------------------
include(CTest)
if(BUILD_TESTING)
  # Prefer an installed GoogleTest; otherwise download it. For offline
  # builds pass -DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=<path to googletest>.
  find_package(GTest 1.14 CONFIG QUIET)
  if(NOT GTest_FOUND)
    include(FetchContent)
    FetchContent_Declare(
      googletest
      URL
        https://github.com/google/googletest/archive/refs/tags/v1.17.0.zip
        DOWNLOAD_EXTRACT_TIMESTAMP
        TRUE
    )
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
    # Use the same (shared) MSVC CRT as the rest of the project.
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)
  endif()

  add_executable(
    fix_hangul_filename_test
    tests/dir_comparer_test.cpp
    tests/hangul_composer_test.cpp
    tests/name_fixer_test.cpp
  )
  target_link_libraries(
    fix_hangul_filename_test
    PRIVATE fix_hangul_filename_core GTest::gtest_main
  )

  include(GoogleTest)
  gtest_discover_tests(fix_hangul_filename_test DISCOVERY_MODE PRE_TEST)
endif()
