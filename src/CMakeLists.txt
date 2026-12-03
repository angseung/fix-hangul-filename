# ---------------------------------------------------------------------------
# Core library
# ---------------------------------------------------------------------------
add_library(
  fix_hangul_filename_core
  STATIC
  dir_comparer.cpp
  hangul_composer.cpp
  name_fixer.cpp
)

target_include_directories(
  fix_hangul_filename_core
  PUBLIC ${PROJECT_SOURCE_DIR}/include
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
add_executable(fix_hangul_filename main.cpp)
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
  target_sources(fix_hangul_filename PRIVATE app.manifest)
endif()

# Directory comparison tool: compare-dirs(.exe)
add_executable(compare_dirs compare_dirs_main.cpp)
target_link_libraries(compare_dirs PRIVATE fix_hangul_filename_core)
target_compile_definitions(
  compare_dirs
  PRIVATE FIX_HANGUL_FILENAME_VERSION="${PROJECT_VERSION}"
)
set_target_properties(compare_dirs PROPERTIES OUTPUT_NAME compare-dirs)

if(WIN32)
  target_sources(compare_dirs PRIVATE app.manifest)
endif()

install(TARGETS fix_hangul_filename compare_dirs RUNTIME DESTINATION bin)
