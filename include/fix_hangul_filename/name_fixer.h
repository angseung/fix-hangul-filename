// Copyright 2026 Playidea Lab
//
// Scans a directory tree for files and folders whose names contain
// decomposed Hangul and renames them to the composed (NFC) form.

#ifndef FIX_HANGUL_FILENAME_INCLUDE_FIX_HANGUL_FILENAME_NAME_FIXER_H_
#define FIX_HANGUL_FILENAME_INCLUDE_FIX_HANGUL_FILENAME_NAME_FIXER_H_

#include <filesystem>
#include <ostream>
#include <string>
#include <vector>

namespace fix_hangul_filename {

struct RenamePlan {
  std::filesystem::path source;  // Current full path.
  std::filesystem::path target;  // Full path after composition.
  bool is_directory = false;
  int depth = 0;  // 1 for direct children of the root directory.
};

struct FixOptions {
  bool apply = false;  // false: dry run, true: actually rename.
};

struct FixStats {
  int scanned = 0;
  int candidates = 0;
  int renamed = 0;
  int conflicts = 0;
  int errors = 0;
};

// Walks |root| recursively (without following directory symlinks) and
// returns every entry whose name changes under Hangul composition. The root
// directory itself is never included. Results are ordered deepest first so
// that children are renamed before their parent directories.
std::vector<RenamePlan> CollectRenamePlans(const std::filesystem::path& root,
                                           std::ostream& log, FixStats* stats);

// Executes (or, in dry-run mode, only reports) the given plans. Each entry
// is printed with its full source path and full target path.
void ExecutePlans(const std::vector<RenamePlan>& plans,
                  const FixOptions& options, std::ostream& out,
                  FixStats* stats);

// Returns |path| as UTF-8 text suitable for console output.
std::string ToUtf8(const std::filesystem::path& path);

}  // namespace fix_hangul_filename

#endif  // FIX_HANGUL_FILENAME_INCLUDE_FIX_HANGUL_FILENAME_NAME_FIXER_H_
