# ---------------------------------------------------------------------------
# Tests (GoogleTest + CTest)
# ---------------------------------------------------------------------------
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
  dir_comparer_test.cpp
  hangul_composer_test.cpp
  name_fixer_test.cpp
)
target_link_libraries(
  fix_hangul_filename_test
  PRIVATE fix_hangul_filename_core GTest::gtest_main
)

include(GoogleTest)
gtest_discover_tests(fix_hangul_filename_test DISCOVERY_MODE PRE_TEST)
