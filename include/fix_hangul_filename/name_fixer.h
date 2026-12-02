// Copyright 2026 Playidea Lab
//
// Scans a directory tree for files and folders whose names contain
// decomposed Hangul and renames them to the composed (NFC) form.

#ifndef FIX_HANGUL_FILENAME_INCLUDE_FIX_HANGUL_FILENAME_NAME_FIXER_H_
#define FIX_HANGUL_FILENAME_INCLUDE_FIX_HANGUL_FILENAME_NAME_FIXER_H_

#include <cstddef>
#include <filesystem>
#include <functional>
#include <ostream>
#include <string>
#include <string_view>
#include <vector>

namespace fix_hangul_filename {

// Maximum length of a single file name component on Windows (NTFS), in
// UTF-16 code units. An NFD name copied from macOS can be longer than this
// and is then cut off at the limit.
inline constexpr std::size_t kMaxNameLength = 255;

struct RenamePlan {
  std::filesystem::path source;  // Current full path.
  std::filesystem::path target;  // Full path after composition.
  bool is_directory = false;
  int depth = 0;  // 1 for direct children of the root directory.
  // The source name looks cut off (see LooksTruncated()), so even the
  // composed name is likely still broken. Renaming it needs confirmation.
  bool maybe_truncated = false;
};

// Asked once per plan with |maybe_truncated| set, in fix mode only.
// Returns true to rename the entry, false to skip it.
using ConfirmFn = std::function<bool(const RenamePlan&)>;

struct FixOptions {
  bool apply = false;  // false: dry run, true: actually rename.
  // If unset, entries with possibly truncated names are skipped.
  ConfirmFn confirm_truncated;
};

struct FixStats {
  int scanned = 0;
  int candidates = 0;
  int truncated = 0;  // Candidates whose name may have been cut off.
  int renamed = 0;
  int skipped = 0;  // Truncated candidates the user chose not to rename.
  int conflicts = 0;
  int errors = 0;
};

// Returns the length of |text| in UTF-16 code units, the unit Windows uses
// for its file name length limit.
std::size_t Utf16Length(std::wstring_view text);

// Returns true if a name looks cut off: |source_name| has reached
// kMaxNameLength, or |composed_name| (the result of ComposeHangul()) still
// contains conjoining jamo, i.e. it ends in the middle of a syllable.
bool LooksTruncated(std::wstring_view source_name,
                    std::wstring_view composed_name);

// Walks |root| recursively (without following directory symlinks) and
// returns every entry whose name changes under Hangul composition. The root
// directory itself is never included. Results are ordered deepest first so
// that children are renamed before their parent directories.
std::vector<RenamePlan> CollectRenamePlans(const std::filesystem::path& root,
                                           std::ostream& log, FixStats* stats);

// Executes (or, in dry-run mode, only reports) the given plans. Each entry
// is printed with its full source path and full target path. In fix mode,
// plans with |maybe_truncated| set are renamed only if
// |options.confirm_truncated| returns true.
void ExecutePlans(const std::vector<RenamePlan>& plans,
                  const FixOptions& options, std::ostream& out,
                  FixStats* stats);

// Returns |path| as UTF-8 text suitable for console output.
std::string ToUtf8(const std::filesystem::path& path);

}  // namespace fix_hangul_filename

#endif  // FIX_HANGUL_FILENAME_INCLUDE_FIX_HANGUL_FILENAME_NAME_FIXER_H_
