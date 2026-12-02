cmake_minimum_required(VERSION 3.21)

project(hangul_nfc_fix
  VERSION 1.0.0
  DESCRIPTION "Fix decomposed (NFD) Hangul file names to NFC"
  LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Statically link the MSVC runtime so the .exe runs without VC++ redist.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# ---------------------------------------------------------------------------
# Core library
# ---------------------------------------------------------------------------
add_library(hangul_nfc_fix_core STATIC
  src/hangul_composer.cc
  src/name_fixer.cc)

target_include_directories(hangul_nfc_fix_core
  PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

if(MSVC)
  target_compile_options(hangul_nfc_fix_core PUBLIC /utf-8 /W4 /permissive-)
  target_compile_definitions(hangul_nfc_fix_core
    PUBLIC UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
else()
  target_compile_options(hangul_nfc_fix_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

# ---------------------------------------------------------------------------
# Executable
# ---------------------------------------------------------------------------
add_executable(hangul_nfc_fix src/main.cc)
target_link_libraries(hangul_nfc_fix PRIVATE hangul_nfc_fix_core)
target_compile_definitions(hangul_nfc_fix
  PRIVATE HANGUL_NFC_FIX_VERSION="${PROJECT_VERSION}")

if(WIN32)
  target_sources(hangul_nfc_fix PRIVATE src/app.manifest)
endif()

install(TARGETS hangul_nfc_fix RUNTIME DESTINATION bin)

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
    FetchContent_Declare(googletest
      URL https://github.com/google/googletest/archive/refs/tags/v1.17.0.zip
      DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)
  endif()

  add_executable(hangul_nfc_fix_test
    tests/hangul_composer_test.cc
    tests/name_fixer_test.cc)
  target_link_libraries(hangul_nfc_fix_test
    PRIVATE hangul_nfc_fix_core GTest::gtest_main)

  include(GoogleTest)
  gtest_discover_tests(hangul_nfc_fix_test DISCOVERY_MODE PRE_TEST)
endif()
